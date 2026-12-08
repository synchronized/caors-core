// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"
#include <catch2/catch_all.hpp>
#include <memory>
#if CAORS_HAS_BACKGROUND_THREADS
#include "caors/execution/thread_pool.h"
#include <barrier>
#include <latch>
#include <thread>
#endif
namespace {
using namespace caors::async;
using namespace caors::execution;
task<int> child(executor_ref to) {
  if (!(co_await schedule_on{to}))
    co_return -1;
  co_return 21;
}
task<int> parent(executor_ref to) { co_return 2 * (co_await child(to)); }
task<int> deep(int depth) {
  if (depth)
    co_return 1 + (co_await deep(depth - 1));
  co_return 0;
}
task<int> wait(shared_operation<int> op) {
  auto value = co_await op;
  co_return *value;
}
task<int> wait_after_switch(executor_ref target, shared_operation<int> op, bool& saw_stop) {
  auto token = co_await this_coro::cancellation_token{};
  if (!(co_await schedule_on{target}))
    co_return -1;
  saw_stop = token.stop_requested();
  co_return *(co_await op);
}
task<int> consume(join_handle<int> op) { co_return co_await std::move(op); }
task<void> increment(int& calls) {
  ++calls;
  co_return;
}
task<void> join_group(scope& target) { co_await target.join(); }
task<void> join_from_child_task(scope& target) { co_await join_group(target); }

TEST_CASE("父任务等待已关闭的子作用域，外部完成后回到各自的执行器") {
  async_runtime rt;
  auto group = rt.root_scope().make_child();
  auto nested = group.make_child();
  manual_executor a{1, 1}, b{1, 1}, work{1, 1};
  auto completion = make_completion<int>(nested);
  REQUIRE(completion);
  auto task = group.spawn(wait(completion->second), executor_ref{work});
  REQUIRE(task);
  auto first = rt.root_scope().spawn(join_group(group), executor_ref{a});
  auto second = rt.root_scope().spawn(join_group(group), executor_ref{b});
  REQUIRE(first);
  REQUIRE(second);
  group.close();
  CHECK_FALSE(make_completion(nested));
  REQUIRE(a.poll() == 1);
  REQUIRE(b.poll() == 1);
  REQUIRE(work.poll() == 1);
  a.close();
  b.close();
  CHECK(group.active_operations() == 2);
  CHECK(rt.active_operations() == 4);
  REQUIRE(completion->first.try_set_value(11));
  CHECK(nested.empty());
  CHECK(a.poll() == 0);
  CHECK(b.poll() == 0);
  REQUIRE(work.poll() == 1);
  CHECK(std::move(*task).get() == 11);
  CHECK(group.empty());
  REQUIRE(a.poll() == 1);
  CHECK(first->ready());
  CHECK_FALSE(second->ready());
  REQUIRE(b.poll() == 1);
  std::move(*first).get();
  std::move(*second).get();
  CHECK(rt.drained());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("卸载场景只撤回本场景的等待，排空后可先于共享资源销毁", "[p05][scene]") {
  const bool texture_first = GENERATE(false, true);
  async_runtime rt;
  auto resources = rt.root_scope().make_child();
  auto scene_b = rt.root_scope().make_child();
  manual_executor game{2}, manager{1};
  auto texture = make_completion<int>(resources);
  REQUIRE(texture);
  auto b = scene_b.spawn(wait(texture->second), executor_ref{game});
  REQUIRE(b);
  {
    auto scene_a = rt.root_scope().make_child();
    auto scene_data = std::make_shared<int>(0);
    const auto script = [](shared_operation<int> op, std::shared_ptr<int> data) -> task<int> {
      *data = *(co_await op);
      co_return *data;
    };
    auto a = scene_a.spawn(script(texture->second, scene_data), executor_ref{game});
    REQUIRE(a);
    REQUIRE(game.poll() == 2);
    REQUIRE_FALSE(a->ready());
    REQUIRE_FALSE(b->ready());

    scene_a.close();
    auto late = scene_a.spawn(wait(texture->second), executor_ref{game});
    REQUIRE_FALSE(late);
    CHECK(late.error() == submit_error::closed);
    auto joined = rt.root_scope().spawn(join_group(scene_a), executor_ref{manager});
    REQUIRE(joined);
    REQUIRE(manager.poll() == 1);
    CHECK_FALSE(joined->ready());
    if (texture_first)
      REQUIRE(texture->first.try_set_value(42));
    scene_a.request_cancel();
    CHECK_FALSE(scene_a.empty());
    CHECK_FALSE(a->ready());
    CHECK(manager.poll() == 0);

    REQUIRE(game.poll() == (texture_first ? 2 : 1));
    REQUIRE(a->ready());
    CHECK(scene_data.use_count() == 1);
    if (texture_first) {
      CHECK(std::move(*a).get() == 42);
      CHECK(*scene_data == 42);
    } else {
      CHECK(a->cancelled());
      CHECK_THROWS_AS(std::move(*a).get(), operation_cancelled);
      CHECK(*scene_data == 0);
      CHECK_FALSE(b->ready());
      CHECK_FALSE(texture->second.ready());
      CHECK(resources.active_operations() == 1);
    }
    CHECK(scene_a.empty());
    REQUIRE(manager.poll() == 1);
    REQUIRE(joined->ready());
    std::move(*joined).get();
  }
  if (!texture_first) {
    REQUIRE(texture->first.try_set_value(42));
    REQUIRE(game.poll() == 1);
  }
  REQUIRE(b->ready());
  CHECK(std::move(*b).get() == 42);
  CHECK(game.poll() == 0);
  CHECK(rt.drained());
}
#endif

TEST_CASE("空作用域可直接汇合，祖先取消传播至后代") {
  async_runtime rt;
  auto group = rt.root_scope().make_child();
  auto nested = group.make_child();
  manual_executor q{1, 0};
  auto joined = rt.root_scope().spawn(join_group(group), executor_ref{q});
  REQUIRE(joined);
  REQUIRE(q.poll() == 1);
  std::move(*joined).get();
  int calls{};
  auto h = nested.spawn(increment(calls), executor_ref{q});
  REQUIRE(h);
  group.request_cancel();
  REQUIRE(q.poll() == 1);
  CHECK(calls == 0);
  CHECK(h->cancelled());
  CHECK(rt.drained());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("汇合拒绝等待自身、祖先及其他运行时，许可不足时可重试") {
  async_runtime rt, foreign;
  auto group = rt.root_scope().make_child();
  manual_executor q{1, 0};
  for (scope* target : {&group, &rt.root_scope(), &foreign.root_scope()}) {
    auto h = group.spawn(join_from_child_task(*target), executor_ref{q});
    REQUIRE(h);
    REQUIRE(q.poll() == 1);
    CHECK_THROWS_AS(std::move(*h).get(), std::logic_error);
  }
  auto producer = make_completion(group);
  REQUIRE(producer);
  auto h = rt.root_scope().spawn(join_group(group), executor_ref{q});
  REQUIRE(h);
  REQUIRE(q.poll() == 1);
  CHECK_THROWS_AS(std::move(*h).get(), std::runtime_error);
  CHECK(group.active_operations() == 1);
  CHECK(producer->first.try_set_cancelled());
  auto retry = rt.root_scope().spawn(join_group(group), executor_ref{q});
  REQUIRE(retry);
  REQUIRE(q.poll() == 1);
  std::move(*retry).get();
  CHECK(rt.drained());
}
#endif
TEST_CASE("已启动父子任务保活并在关闭后回到父执行器") {
  manual_executor home{1, 1}, other{0, 1};
  async_runtime runtime;
  auto joined = runtime.root_scope().spawn(parent(executor_ref{other}), executor_ref{home});
  REQUIRE(joined);
  home.poll();
  home.close();
  other.close();
  runtime.close();
  CHECK(other.poll() == 1);
  CHECK_FALSE(joined->ready());
  CHECK(home.poll() == 1);
  CHECK(std::move(*joined).get() == 42);
  CHECK(runtime.drained());
}
TEST_CASE("任务可在接纳失败后重试，深层的同域返回共用一个工作项") {
  async_runtime rt;
  manual_executor empty{0, 0}, home{1, 0};
  auto pending = deep(4096);
  CHECK_FALSE(rt.root_scope().spawn(std::move(pending), executor_ref{empty}));
  auto h = rt.root_scope().spawn(std::move(pending), executor_ref{home});
  REQUIRE(h);
  CHECK(home.poll() == 1);
  CHECK(std::move(*h).get() == 4096);
}
TEST_CASE("外部完成与多个等待方分别排空，join 可由父任务消费") {
  async_runtime rt;
  manual_executor a{2, 2}, b{1, 1};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  auto first = rt.root_scope().spawn(wait(pair->second), executor_ref{a});
  auto second = rt.root_scope().spawn(wait(pair->second), executor_ref{b});
  REQUIRE(first);
  REQUIRE(second);
  auto joined = rt.root_scope().spawn(consume(std::move(*first)), executor_ref{a});
  REQUIRE(joined);
  a.poll();
  b.poll();
  a.close();
  b.close();
  rt.close();
  CHECK(pair->first.try_set_value(7));
  CHECK_FALSE(pair->first.try_set_cancelled());
  CHECK_FALSE(second->ready());
  CHECK(b.poll() == 1);
  CHECK(a.poll() == 1);
  CHECK(a.poll() == 1);
  CHECK(std::move(*joined).get() == 7);
  CHECK(std::move(*second).get() == 7);
  CHECK(rt.drained());
}
TEST_CASE("共享等待开始前已取消，或已发布结果后才取消") {
  async_runtime rt;
  manual_executor a{1, 1}, b{1, 1};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  bool saw_stop{};
  auto h = rt.root_scope().spawn(wait_after_switch(executor_ref{b}, pair->second, saw_stop),
                                 executor_ref{a});
  REQUIRE(h);
  REQUIRE(a.poll() == 1);
  SECTION("开始共享等待时已经取消") {
    REQUIRE(h->request_cancel());
    REQUIRE(b.poll() == 1);
    CHECK(saw_stop);
    CHECK(h->cancelled());
    CHECK_FALSE(pair->second.ready());
    REQUIRE(pair->first.try_set_value(19));
  }
  SECTION("结果已发布但续体尚未执行") {
    REQUIRE(b.poll() == 1);
    CHECK_FALSE(saw_stop);
    REQUIRE(pair->first.try_set_value(19));
    REQUIRE(h->request_cancel());
    REQUIRE(b.poll() == 1);
    CHECK(std::move(*h).get() == 19);
  }
  CHECK(b.poll() == 0);
  CHECK(rt.drained());
}
TEST_CASE("取消已入队的任务会在释放帧后才报告完成") {
  int calls{};
  async_runtime rt;
  manual_executor q{1, 0};
  auto joined = rt.root_scope().spawn(increment(calls), executor_ref{q});
  REQUIRE(joined);
  rt.request_cancel();
  CHECK_FALSE(joined->ready());
  CHECK(q.poll() == 1);
  CHECK(rt.drained());
  CHECK(calls == 0);
#if CAORS_HAS_EXCEPTIONS
  CHECK_THROWS_AS(std::move(*joined).get(), operation_cancelled);
#endif
}
TEST_CASE("取消单个句柄不影响同一 scope 下的其他操作，外部生产者保持活动") {
  async_runtime rt;
  manual_executor q{2, 2};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  auto a = rt.root_scope().spawn(wait(pair->second), executor_ref{q});
  auto b = rt.root_scope().spawn(wait(pair->second), executor_ref{q});
  REQUIRE(a);
  REQUIRE(b);
  CHECK(q.poll() == 2);
  q.close();
  REQUIRE(a->request_cancel());
  rt.close();
  CHECK(rt.active_operations() == 3);
  CHECK(q.poll() == 1);
  CHECK(a->cancelled());
  CHECK_FALSE(b->ready());
  CHECK(rt.active_operations() == 2);
  SECTION("其他等待者仍可收到结果") {
    REQUIRE(pair->first.try_set_value(7));
    REQUIRE(q.poll() == 1);
    CHECK(std::move(*b).get() == 7);
  }
  SECTION("最后一个等待者取消后生产者独立排空") {
    rt.request_cancel();
    REQUIRE(q.poll() == 1);
    CHECK(b->cancelled());
    CHECK(rt.active_operations() == 1);
    CHECK_FALSE(pair->second.ready());
    CHECK(pair->first.try_set_value(7));
    CHECK(q.poll() == 0);
  }
  CHECK(rt.drained());
}
#if CAORS_HAS_EXCEPTIONS
TEST_CASE("关闭接纳先于分配，分配失败归还席位并保留惰性任务") {
  async_runtime rt{{.resource = *std::pmr::null_memory_resource(), .max_active_operations = 1}};
  manual_executor queue{1, 0};
  int calls{};
  auto pending = increment(calls);
  CHECK_THROWS_AS(rt.root_scope().spawn(std::move(pending), executor_ref{queue}), std::bad_alloc);
  CHECK(rt.drained());
  rt.close();
  auto closed = make_completion(rt);
  REQUIRE_FALSE(closed);
  CHECK(closed.error() == submit_error::closed);
  async_runtime retry;
  auto accepted = retry.root_scope().spawn(std::move(pending), executor_ref{queue});
  REQUIRE(accepted);
  CHECK(queue.poll() == 1);
  CHECK(calls == 1);
}
#endif

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("外部生产者放弃、提前完成和跨运行时等待报告相应结果") {
  async_runtime rt, foreign;
  manual_executor q{1, 0};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  auto other = foreign.root_scope().spawn(wait(pair->second), executor_ref{q});
  REQUIRE(other);
  q.poll();
  CHECK_THROWS_AS(std::move(*other).get(), std::logic_error);
  {
    auto abandoned = std::move(pair->first);
  }
  CHECK(rt.drained());
  auto h = rt.root_scope().spawn(wait(pair->second), executor_ref{q});
  REQUIRE(h);
  q.poll();
  CHECK_THROWS_AS(std::move(*h).get(), operation_cancelled);
  auto early = make_completion<int>(rt);
  REQUIRE(early);
  REQUIRE(early->first.try_set_value(9));
  auto completed = rt.root_scope().spawn(wait(early->second), executor_ref{q});
  REQUIRE(completed);
  q.poll();
  CHECK(std::move(*completed).get() == 9);
}
#endif
#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("请求取消后运行中的脚本可完成当前计算，作用域等它退出", "[p05][scene]") {
  async_runtime rt;
  auto scene = rt.root_scope().make_child();
  thread_pool worker{{.worker_count = 1, .queue_capacity = 1}};
  std::latch running{1}, finish_step{1};
  const auto script = [](std::latch& started, std::latch& proceed) -> task<bool> {
    auto token = co_await this_coro::cancellation_token{};
    started.count_down();
    proceed.wait();
    co_return token.stop_requested();
  };
  auto h = scene.spawn(script(running, finish_step), executor_ref{worker});
  REQUIRE(h);
  running.wait();
  scene.close();
  scene.request_cancel();
  CHECK_FALSE(scene.empty());
  CHECK_FALSE(h->ready());
  finish_step.count_down();
  REQUIRE(worker.join());
  REQUIRE(h->ready());
  CHECK_FALSE(h->cancelled());
  CHECK(std::move(*h).get());
  CHECK(scene.empty());
}
TEST_CASE("登记汇合与最后一个外部生产者结束并发时总能排空") {
  for (int i = 0; i < 32; ++i) {
    async_runtime rt;
    auto group = rt.root_scope().make_child();
    manual_executor q{1, 1};
    auto producer = make_completion(group);
    REQUIRE(producer);
    auto joined = rt.root_scope().spawn(join_group(group), executor_ref{q});
    REQUIRE(joined);
    group.close();
    std::barrier start{2};
    std::thread external{[&] {
      start.arrive_and_wait();
      producer->first.try_set_value();
    }};
    start.arrive_and_wait();
    q.poll();
    external.join();
    q.poll();
    REQUIRE(joined->ready());
    std::move(*joined).get();
    CHECK(rt.drained());
  }
}
TEST_CASE("关闭与新根任务竞争只产生完整接纳或拒绝") {
  for (int i = 0; i < 32; ++i) {
    async_runtime rt;
    manual_executor q{1, 0};
    int calls{};
    auto pending = increment(calls);
    std::barrier start{2};
    std::thread close{[&] {
      start.arrive_and_wait();
      rt.close();
    }};
    start.arrive_and_wait();
    auto h = rt.root_scope().spawn(std::move(pending), executor_ref{q});
    close.join();
    CHECK_FALSE(make_completion(rt));
    q.poll();
    if (h) {
      CHECK(h->ready());
      CHECK(calls == 1);
    } else {
      CHECK(h.error() == submit_error::closed);
      CHECK(calls == 0);
    }
    CHECK(rt.drained());
  }
}
TEST_CASE("生产者完成与等待者注销竞争只投递一次") {
  for (int i = 0; i < 32; ++i) {
    async_runtime rt;
    manual_executor q{1, 1};
    auto pair = make_completion<int>(rt);
    REQUIRE(pair);
    auto h = rt.root_scope().spawn(wait(pair->second), executor_ref{q});
    REQUIRE(h);
    REQUIRE(q.poll() == 1);
    std::barrier start{2};
    std::thread external{[&] {
      start.arrive_and_wait();
      pair->first.try_set_value(17);
    }};
    start.arrive_and_wait();
    h->request_cancel();
    external.join();
    REQUIRE(q.poll() == 1);
    REQUIRE(h->ready());
    if (!h->cancelled())
      CHECK(std::move(*h).get() == 17);
    CHECK(q.poll() == 0);
    CHECK(rt.drained());
  }
}
TEST_CASE("外部生产者与等待者并发，只有一个值获胜") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 1, .continuation_capacity = 1}};
  for (int i = 0; i < 32; ++i) {
    async_runtime rt;
    auto pair = make_completion<int>(rt);
    REQUIRE(pair);
    auto h = rt.root_scope().spawn(wait(pair->second), executor_ref{pool});
    REQUIRE(h);
    std::barrier start{2};
    bool won{};
    std::thread external{[&] {
      start.arrive_and_wait();
      won = pair->first.try_set_value(1);
    }};
    start.arrive_and_wait();
    bool local = pair->first.try_set_value(2);
    external.join();
    while (!rt.drained())
      std::this_thread::yield();
    CHECK(local != won);
    CHECK(std::move(*h).get() == (won ? 1 : 2));
  }
  REQUIRE(pool.join());
}
#endif
} // namespace
