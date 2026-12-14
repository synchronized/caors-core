// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif
#include <array>
#include <cstdint>
#include <memory_resource>
#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include "caors/execution/thread_pool.h"
#include <barrier>
#include <chrono>
#include <latch>
#include <semaphore>
#endif

namespace {
using namespace caors::jobs;
using namespace caors;
void nop(job_context&) noexcept {}

TEST_CASE("构图拒绝非法边及有向环") {
  job_graph_builder builder;
  auto a = builder.add(nop), b = builder.add(nop);
  CHECK(builder.precede(a, a).error() == job_error::invalid);
  CHECK(builder.precede(a, 99).error() == job_error::invalid);
  REQUIRE(builder.precede(a, b));
  CHECK(builder.precede(a, b).error() == job_error::duplicate_edge);
  REQUIRE(builder.precede(b, a));
  CHECK(std::move(builder).build().error() == job_error::cycle);
}
TEST_CASE("静态图接纳失败可重试，关闭后仍兑现后继，协程在原执行器读取终态") {
  manual_executor q{0, 2}, host{1, 1};
  scheduler s{executor_ref{q}, 1};
  caors::async_runtime rt;
  job_graph_builder builder;
  int value{};
  auto first = builder.add([&](job_context&) noexcept { value = 7; });
  auto second = builder.add([&](job_context&) noexcept { value *= 6; });
  REQUIRE(builder.precede(first, second));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto held = q.reserve_continuation();
  REQUIRE(held);
  CHECK(s.submit(*graph).error() == job_error::full);
  CHECK(q.poll() == 0);
  CHECK(value == 0);
  CHECK(s.drained());
  CHECK(q.reserve_continuation());
  held->reset();
  auto run = s.submit(*graph);
  REQUIRE(run);
  CHECK(s.submit(*graph).error() == job_error::busy);
  auto joined = rt.root_scope().spawn(caors::integration::await_job(*run), executor_ref{host});
  REQUIRE(joined);
  host.poll();
  host.close();
  rt.close();
  s.close();
  q.close();
  CHECK(q.poll() == 1);
  CHECK(value == 7);
  CHECK_FALSE(run->ready());
  CHECK(q.poll() == 1);
  CHECK(value == 42);
  CHECK(s.drained());
  CHECK_FALSE(joined->ready());
  host.poll();
  CHECK(std::move(*joined).get() == job_status::succeeded);
  CHECK(rt.drained());
  CHECK(s.submit(*graph).error() == job_error::closed);
}
TEST_CASE("取消或失败跳过后继，完成回调恰好一次且可重入查询") {
  manual_executor q{0, 2};
  scheduler s{executor_ref{q}, 1};
  job_graph_builder builder;
  bool ran{}, nested_rejected{};
  std::optional<job_run> handle;
  auto a = builder.add([&](job_context& ctx) noexcept {
    const auto waited = handle->wait();
    const auto helped = s.help_until(*handle);
    nested_rejected = !waited && waited.error() == job_error::forbidden && !helped &&
                      helped.error() == job_error::forbidden && s.pump(1) == 0;
    ctx.fail();
  });
  auto b = builder.add([&](job_context&) noexcept { ran = true; });
  REQUIRE(builder.precede(a, b));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  handle = *run;
  int calls{};
  auto observe = [&] {
    run->on_complete(
        caors::unique_function<void(job_status) noexcept>{[&](job_status status) noexcept {
          if (run->status() == status)
            ++calls;
        }});
  };
  observe();
  SECTION("执行中显式失败") {
    q.poll();
    CHECK(nested_rejected);
    CHECK(run->status() == job_status::failed);
  }
  SECTION("未开始时取消") {
    REQUIRE(run->request_cancel());
    CHECK(run->status() == job_status::cancelled);
    q.poll();
  }
  observe();
  CHECK(calls == 2);
  CHECK_FALSE(ran);
  CHECK_FALSE(run->request_cancel());
  CHECK(s.drained());
}
TEST_CASE("节点失败沿依赖边传播，关闭后独立分支仍能排空", "[jobs.failure]") {
  // 宽批次同时包含应跳过与可执行的节点；一轮只协助一个节点可观察中间状态。
  const bool assist = GENERATE(false, true);
  const bool fail_first = GENERATE(false, true);
  manual_executor queue{0};
  scheduler s{executor_ref{queue}, 2, 1};
  job_graph_builder builder;
  int blocked{}, independent{}, notifications{};
  bool local_stop{}, unrelated_stop{};
  auto fail = [&](job_context& ctx) noexcept {
    auto copy = ctx;
    copy.fail();
    local_stop = ctx.stop_requested();
  };
  auto succeed = [&](job_context& ctx) noexcept {
    unrelated_stop = ctx.stop_requested();
    ++independent;
  };
  auto first = fail_first ? builder.add(fail) : builder.add(succeed);
  auto second = fail_first ? builder.add(succeed) : builder.add(fail);
  auto bad = fail_first ? first : second;
  auto root = fail_first ? second : first;
  auto skip = [&](job_context&) noexcept { ++blocked; };
  auto left = builder.add(skip), right = builder.add(skip), merge = builder.add(skip);
  auto leaf = builder.add([&](job_context&) noexcept { ++independent; });
  REQUIRE(builder.precede(bad, left));
  REQUIRE(builder.precede(left, right));
  REQUIRE(builder.precede(left, merge));
  REQUIRE(builder.precede(right, merge));
  REQUIRE(builder.precede(root, merge));
  REQUIRE(builder.precede(root, leaf));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  job_status observed{};
  run->on_complete(
      caors::unique_function<void(job_status) noexcept>{[&](job_status status) noexcept {
        observed = status;
        ++notifications;
      }});
  s.close();
  queue.close();
  CHECK(s.submit(*graph).error() == job_error::closed);
  if (assist) {
    CHECK(s.pump(1) == 1);
    CHECK_FALSE(run->ready());
    CHECK(notifications == 0);
  }
  while (queue.poll()) {
  }
  CHECK(local_stop);
  CHECK_FALSE(unrelated_stop);
  CHECK(independent == 2);
  CHECK(blocked == 0);
  CHECK(run->status() == job_status::failed);
  CHECK(notifications == 1);
  CHECK(observed == job_status::failed);
  CHECK(s.drained());
  CHECK(queue.state() == executor_state::stopped);
}

TEST_CASE("节点临时资源在回调退出时回滚，嵌套轮询保留外层数据", "[jobs.scratch]") {
  const auto outcome = GENERATE(job_status::succeeded, job_status::failed, job_status::cancelled);
  const bool assist = GENERATE(false, true);
  manual_executor host{0}, nested{0};
  scheduler outer{executor_ref{host}, 1, 1}, inner{executor_ref{nested}};
  int destroyed{}, value{};
  std::uintptr_t first{}, nested_address{}, reused{};
  struct alignas(64) temporary {
    int& destroyed;
    int payload = 42;
    explicit temporary(int& count) noexcept : destroyed(count) {}
    ~temporary() { ++destroyed; }
  };
  job_graph_builder child;
  child.add([&](job_context& ctx) noexcept {
    std::pmr::vector<temporary> local{&ctx.scratch_resource()};
    local.emplace_back(destroyed);
    nested_address = reinterpret_cast<std::uintptr_t>(local.data());
  });
  auto child_graph = std::move(child).build();
  REQUIRE(child_graph);
  auto child_run = inner.submit(*child_graph);
  REQUIRE(child_run);

  std::optional<job_run> current;
  job_graph_builder builder;
  builder.add([&](job_context& ctx) noexcept {
    std::pmr::vector<temporary> local{&ctx.scratch_resource()};
    local.emplace_back(destroyed);
    first = reinterpret_cast<std::uintptr_t>(local.data());
    nested.poll();
    value = local.front().payload;
    if (outcome == job_status::failed)
      ctx.fail();
    if (outcome == job_status::cancelled)
      (void)current->request_cancel();
  });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = outer.submit(*graph);
  REQUIRE(run);
  current = *run;
  if (assist)
    CHECK(outer.pump(1) == 1);
  while (host.poll()) {
  }
  CHECK(run->status() == outcome);
  CHECK(destroyed == 2);
  job_graph_builder followup;
  followup.add([&](job_context& ctx) noexcept {
    std::pmr::vector<temporary> local{&ctx.scratch_resource()};
    local.emplace_back(destroyed);
    reused = reinterpret_cast<std::uintptr_t>(local.data());
  });
  auto next_graph = std::move(followup).build();
  REQUIRE(next_graph);
  auto next = outer.submit(*next_graph);
  REQUIRE(next);
  host.poll();
  CHECK(next->status() == job_status::succeeded);
  CHECK(first != 0);
  CHECK(first % alignof(temporary) == 0);
  CHECK(nested_address != first);
  CHECK(reused == first);
  CHECK(value == 42);
  CHECK(destroyed == 3);
  CHECK(child_run->status() == job_status::succeeded);
  CHECK(inner.drained());
  CHECK(outer.drained());
}

TEST_CASE("归约按连续块合并，空输入发布初值，取消前未开始的合并不写结果", "[jobs.reduce]") {
  manual_executor queue{0};
  scheduler s{executor_ref{queue}, 1};
  const std::array data{10, 3, 2, 1, 4};
  const auto subtract = [](int a, int b) noexcept { return a - b; };
  int out = -1;
  SECTION("尾部不足一块，先得到 7、1、4，再从 100 依次扣减") {
    auto run = parallel_reduce(s, std::span{data}, 2, 100, out, subtract);
    REQUIRE(run);
    while (queue.poll()) {
    }
    CHECK(run->status() == job_status::succeeded);
    CHECK(out == 88);
  }
  SECTION("空输入") {
    auto run = parallel_reduce(s, std::span<const int>{}, 2, 100, out, subtract);
    REQUIRE(run);
    queue.poll();
    CHECK(run->status() == job_status::succeeded);
    CHECK(out == 100);
  }
  SECTION("部分块算完后取消") {
    auto run = parallel_reduce(s, std::span{data}, 2, 100, out, subtract);
    REQUIRE(run);
    REQUIRE(s.pump(1) == 1);
    CHECK(run->request_cancel());
    while (queue.poll()) {
    }
    CHECK(run->status() == job_status::cancelled);
    CHECK(out == -1);
  }
  CHECK(s.drained());
}

TEST_CASE("有限协助轮换多个图，固定分块归约与执行顺序无关") {
  manual_executor q{0, 12};
  scheduler s{executor_ref{q}, 2, 1};
  std::array<int, 8> data{};
  auto a = parallel_for(s, data.size(), 2, [&](std::size_t i) noexcept { data[i] = int(i + 1); });
  int other{};
  auto b = parallel_for(s, 1, 1, [&](std::size_t) noexcept { ++other; });
  REQUIRE(a);
  REQUIRE(b);
  CHECK(s.pump(0) == 0);
  CHECK(s.pump(2) == 2);
  CHECK(other == 1);
  while (!s.drained())
    q.poll();
  auto edit = parallel_for_each(s, std::span{data}, 2, [](int& v) noexcept { v *= 2; });
  REQUIRE(edit);
  while (!s.drained())
    q.poll();
  int out{};
  auto fold = parallel_reduce(s, std::span<const int, 8>{data}, 2, 100, out,
                              [](int a, int b) noexcept { return a - b; });
  REQUIRE(fold);
#if CAORS_HAS_BACKGROUND_THREADS
  REQUIRE(s.help_until(*fold));
#else
  CHECK(s.help_until(*fold).error() == job_error::forbidden);
  CHECK(fold->wait().error() == job_error::forbidden);
#endif
  while (!s.drained())
    q.poll();
  CHECK(out == 108);
  CHECK(parallel_for(s, 1, 0, [](std::size_t) noexcept {}).error() == job_error::invalid);
}
TEST_CASE("撤回 await_job 后生产者保活到图真正结束") {
  manual_executor backend{0, 1}, host{1, 1};
  scheduler s{executor_ref{backend}};
  caors::async_runtime rt;
  auto run = parallel_for(s, 1, 1, [](std::size_t) noexcept {});
  REQUIRE(run);
  auto h = rt.root_scope().spawn(caors::integration::await_job(*run), executor_ref{host});
  REQUIRE(h);
  host.poll();
  REQUIRE(h->request_cancel());
  host.poll();
  CHECK(h->cancelled());
  CHECK_FALSE(rt.drained());
  CHECK_FALSE(run->ready());
  backend.poll();
  CHECK(rt.drained());
  CHECK(run->status() == job_status::succeeded);
}
TEST_CASE("长链受每轮预算约束，显式协助可与自动调度交错") {
  manual_executor queue{0, 12};
  scheduler s{executor_ref{queue}, 3};
  int next{};
  bool ordered = true;
  job_graph_builder builder;
  for (int i = 0; i < 12; ++i) {
    auto id = builder.add([&, i](job_context&) noexcept { ordered &= next++ == i; });
    if (id)
      REQUIRE(builder.precede(id - 1, id));
  }
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  queue.close();
  CHECK(queue.poll() == 1);
  CHECK(next == 3);
  CHECK(s.pump(2) == 2);
  CHECK(next == 5);
  while (!s.drained())
    queue.poll();
  CHECK(next == 12);
  CHECK(ordered);
  CHECK(run->status() == job_status::succeeded);
}
#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("取消在途节点后等待真实退出才发布终态") {
  thread_pool pool{{.worker_count = 1, .queue_capacity = 0, .continuation_capacity = 2}};
  scheduler s{executor_ref{pool}};
  std::latch entered{1}, release{1};
  bool cleaned{}, successor{};
  job_graph_builder builder;
  auto a = builder.add([&](job_context& ctx) noexcept {
    entered.count_down();
    release.wait();
    cleaned = ctx.stop_requested();
  });
  auto b = builder.add([&](job_context&) noexcept { successor = true; });
  REQUIRE(builder.precede(a, b));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  entered.wait();
  CHECK(run->request_cancel());
  CHECK_FALSE(run->ready());
  release.count_down();
  auto status = run->wait();
  REQUIRE(status);
  CHECK(*status == job_status::cancelled);
  CHECK(cleaned);
  CHECK_FALSE(successor);
  REQUIRE(pool.join());
}
TEST_CASE("在途失败和整图取消都等待节点退出，失败优先", "[jobs.failure]") {
  const bool cancel = GENERATE(false, true);
  thread_pool pool{{.worker_count = 2, .queue_capacity = 0}};
  scheduler s{executor_ref{pool}, 1, 2};
  std::latch entered{2}, release{1};
  bool sibling_stopped{}, child_ran{};
  job_graph_builder builder;
  builder.add([&](job_context& ctx) noexcept {
    entered.count_down();
    release.wait();
    ctx.fail();
  });
  auto sibling = builder.add([&](job_context& ctx) noexcept {
    entered.count_down();
    release.wait();
    sibling_stopped = ctx.stop_requested();
  });
  auto child = builder.add([&](job_context&) noexcept { child_ran = true; });
  REQUIRE(builder.precede(sibling, child));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  entered.wait();
  s.close();
  pool.close();
  if (cancel) {
    CHECK(run->request_cancel());
    CHECK_FALSE(run->request_cancel());
  }
  CHECK_FALSE(run->ready());
  CHECK_FALSE(s.drained());
  release.count_down();
  REQUIRE(pool.join());
  CHECK(run->status() == job_status::failed);
  CHECK(sibling_stopped == cancel);
  CHECK(child_ran == !cancel);
  CHECK(s.drained());
}
TEST_CASE("两个 worker 的节点同时持有独立临时内存", "[jobs.scratch]") {
  thread_pool pool{{.worker_count = 2}};
  scheduler s{executor_ref{pool}, 1, 2};
  std::array<std::uintptr_t, 2> resources{};
  std::array<int, 2> results{};
  std::barrier together{2};
  job_graph_builder builder;
  for (int i = 0; i < 2; ++i) {
    builder.add([&, i](job_context& ctx) noexcept {
      auto& scratch = ctx.scratch_resource();
      resources[i] = reinterpret_cast<std::uintptr_t>(&scratch);
      std::pmr::vector<int> local{&scratch};
      local.push_back(41 + i);
      together.arrive_and_wait();
      results[i] = local.front();
    });
  }
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = s.submit(*graph);
  REQUIRE(run);
  REQUIRE(pool.join());
  CHECK(resources[0] != resources[1]);
  CHECK(results[0] == 41);
  CHECK(results[1] == 42);
  CHECK(run->status() == job_status::succeeded);
  CHECK(s.drained());
}
TEST_CASE("两个 worker 并行发布数据，依赖合并后可见") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 0, .continuation_capacity = 4}};
  scheduler s{executor_ref{pool}, 1};
  std::barrier together{2};
  std::array<int, 2> values{};
  int sum{};
  job_graph_builder builder;
  auto a = builder.add([&](job_context&) noexcept {
    together.arrive_and_wait();
    values[0] = 20;
  });
  auto b = builder.add([&](job_context&) noexcept {
    together.arrive_and_wait();
    values[1] = 22;
  });
  auto c = builder.add([&](job_context&) noexcept { sum = values[0] + values[1]; });
  REQUIRE(builder.precede(a, c));
  REQUIRE(builder.precede(b, c));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  for (int i = 0; i < 25; ++i) {
    auto run = s.submit(*graph);
    REQUIRE(run);
    REQUIRE(run->wait());
    CHECK(sum == 42);
  }
  s.close();
  REQUIRE(pool.join());
  CHECK(s.drained());
}
#endif
#if CAORS_HAS_EXCEPTIONS
TEST_CASE("图提交遇到续体扩容失败时归还已预约的席位，允许重试", "[p05]") {
  caors::tests::failing_resource storage;
  manual_executor host{0, continuation_slots::growing(1), storage};
  scheduler s{executor_ref{host}, 1};
  job_graph_builder builder;
  int calls{};
  auto count = [&](job_context&) noexcept { ++calls; };
  auto a = builder.add(count), b = builder.add(count);
  REQUIRE(builder.precede(a, b));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  storage.fail_at = storage.allocations + 1;
  auto failed = s.submit(*graph);
  REQUIRE_FALSE(failed);
  CHECK(failed.error() == job_error::out_of_memory);
  CHECK(s.drained());
  CHECK(host.poll() == 0);
  CHECK(calls == 0);
  auto run = s.submit(*graph);
  REQUIRE(run);
  s.close();
  host.close();
  while (host.poll()) {
  }
  CHECK(run->status() == job_status::succeeded);
  CHECK(calls == 2);
  CHECK(s.drained());
}
#endif
#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("持续驱动共享两个席位且每次运行最多占用一个", "[jobs.driver]") {
  std::atomic<unsigned> first{}, second{};
  std::counting_semaphore<8> started{0};
  std::latch release{1};
  auto make = [&](std::atomic<unsigned>& count) {
    job_graph_builder builder;
    for (int i = 0; i < 4; ++i) {
      builder.add([&](job_context&) noexcept {
        ++count;
        started.release();
        release.wait();
      });
    }
    return std::move(builder).build().value();
  };
  auto a = make(first), b = make(second);
  thread_pool pool{{.worker_count = 3}};
  auto owner = scheduler::with_drivers(driver_executor_ref{pool}, {1, 2, 1});
  REQUIRE(owner);
  auto left = (*owner)->submit(a);
  auto right = (*owner)->submit(b);
  (*owner)->close();
  pool.close();
  const bool both = started.try_acquire_for(std::chrono::seconds{10}) &&
                    started.try_acquire_for(std::chrono::seconds{10});
  const auto first_active = first.load(), second_active = second.load();
  release.count_down();
  REQUIRE(pool.join());
  REQUIRE(left);
  REQUIRE(right);
  CHECK(both);
  CHECK(first_active == 1);
  CHECK(second_active == 1);
  CHECK(first == 4);
  CHECK(second == 4);
  CHECK(left->status() == job_status::succeeded);
  CHECK(right->status() == job_status::succeeded);
  CHECK((*owner)->drained());
}
#endif
} // namespace
