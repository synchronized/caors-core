// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/as_result.h"
#include "caors/async/completion.h"
#include "caors/async/when.h"
#include "caors/execution/manual_executor.h"
#include "caors/memory/tracking.h"
#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace {
using namespace caors;
task<int> read(shared_operation<int> source) { co_return *(co_await source); }
TEST_CASE("组合等待保留所有句柄，失败也计入终态") {
  manual_executor q{5, 4};
  async_runtime rt;
  auto& root = rt.root_scope();
  executor_ref target{q};
  auto x = make_completion<int>(rt), y = make_completion<int>(rt);
  REQUIRE(x);
  REQUIRE(y);
  auto a = root.spawn(read(x->second), target), b = root.spawn(read(y->second), target);
  REQUIRE(a);
  REQUIRE(b);
  auto any = root.spawn(when_any(*a, *b), target);
  auto all = root.spawn(when_all(*a, *b), target);
  REQUIRE(any);
  REQUIRE(all);
  q.poll();
  SECTION("第二项先取消") {
    y->first.try_set_cancelled();
    q.poll();
    q.poll();
    REQUIRE(any->ready());
    CHECK(std::move(*any).get() == 1);
    CHECK(b->cancelled());
    CHECK_FALSE(a->ready());
    CHECK_FALSE(all->ready());
  }
  SECTION("撤回组合等待保留输入") {
    any->request_cancel();
    q.poll();
    CHECK(any->cancelled());
    y->first.try_set_value(9);
  }
  x->first.try_set_value(7);
  q.poll();
  q.poll();
  REQUIRE(all->ready());
  std::move(*all).get();
  CHECK(std::move(*a).get() == 7);
  CHECK(rt.drained());
}
task<int> inspect(async_runtime& expected) {
  auto& rt = co_await this_coro::runtime{};
  auto target = co_await this_coro::executor{};
  if (&rt != &expected || !target.reserve_continuation())
    co_return -1;
  if (!(co_await yield{}))
    co_return -2;
  co_return 42;
}
TEST_CASE("yield 将恢复排到下一轮，as_result 保留值") {
  manual_executor q{2, 1};
  async_runtime rt;
  auto h = rt.root_scope().spawn(as_result(inspect(rt)), executor_ref{q});
  auto empty = rt.root_scope().spawn(when_all(), executor_ref{q});
  REQUIRE(h);
  REQUIRE(empty);
  q.poll();
  CHECK(empty->ready());
  CHECK_FALSE(h->ready());
  q.poll();
  CHECK(*std::move(*h).get() == 42);
}
#if CAORS_HAS_EXCEPTIONS
TEST_CASE("拒绝跨运行时或无许可的组合等待时保留输入句柄") {
  async_runtime rt, foreign;
  manual_executor local{1, 1}, observer{1, 0};
  auto gate = make_completion<int>(rt);
  REQUIRE(gate);
  auto h = rt.root_scope().spawn(read(gate->second), executor_ref{local});
  REQUIRE(h);
  local.poll();
  for (auto* runtime : {&rt, &foreign}) {
    auto rejected = runtime->root_scope().spawn(as_result(when_any(*h)), executor_ref{observer});
    REQUIRE(rejected);
    observer.poll();
    auto result = std::move(*rejected).get();
    REQUIRE_FALSE(result);
    REQUIRE(result.error());
    try {
      std::rethrow_exception(result.error());
    } catch (const std::runtime_error&) {
      CHECK(runtime == &rt);
    } catch (const std::logic_error&) {
      CHECK(runtime == &foreign);
    }
  }
  gate->first.try_set_value(19);
  local.poll();
  auto retry = rt.root_scope().spawn(when_any(*h, *h), executor_ref{observer});
  REQUIRE(retry);
  observer.poll();
  CHECK(std::move(*retry).get() == 0);
  CHECK(std::move(*h).get() == 19);
}
#endif
#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("两个执行器竞争完成时组合等待只恢复一次") {
  for (int i = 0; i < 24; ++i) {
    async_runtime rt;
    manual_executor left{1, 1}, right{1, 1}, observe{1, 1};
    auto x = make_completion<int>(rt), y = make_completion<int>(rt);
    REQUIRE(x);
    REQUIRE(y);
    auto a = rt.root_scope().spawn(read(x->second), executor_ref{left});
    auto b = rt.root_scope().spawn(read(y->second), executor_ref{right});
    REQUIRE(a);
    REQUIRE(b);
    auto pick = rt.root_scope().spawn(when_any(*a, *b), executor_ref{observe});
    REQUIRE(pick);
    left.poll();
    right.poll();
    observe.poll();
    x->first.try_set_value(1);
    y->first.try_set_value(2);
    std::barrier start{2};
    std::thread worker{[&] {
      start.arrive_and_wait();
      left.poll();
    }};
    start.arrive_and_wait();
    right.poll();
    const auto early = observe.poll();
    worker.join();
    REQUIRE(early + observe.poll() == 1);
    CHECK(std::move(*pick).get() < 2);
    CHECK(observe.poll() == 0);
    CHECK(rt.drained());
  }
}
#endif
} // namespace

namespace {
TEST_CASE("动态共享组合复制输入，重复观察与生产者取消均按位置计入终态", "[async][dynamic]") {
  manual_executor executor{2, 2};
  async_runtime runtime;
  auto& root = runtime.root_scope();
  auto a = make_completion<int>(runtime).value();
  auto b = make_completion<int>(runtime).value();
  std::vector<shared_operation<int>> list{a.second, b.second, a.second};
  auto any = root.spawn(when_any<int>(list), executor_ref{executor}).value();
  auto all = root.spawn(when_all<int>(list), executor_ref{executor}).value();
  list.clear();
  REQUIRE(executor.poll() == 2);
  REQUIRE(b.first.try_set_cancelled());
  REQUIRE(executor.poll() == 1);
  auto selected = std::move(any).get();
  REQUIRE(selected);
  CHECK(*selected == 1);
  CHECK_FALSE(all.ready());
  REQUIRE(a.first.try_set_value(21));
  REQUIRE(executor.poll() == 1);
  REQUIRE(std::move(all).get());
  CHECK(**a.second.try_get() == 21);
  CHECK(b.second.try_get().error().code == operation_errc::cancelled);
}

TEST_CASE("动态组合空输入、跨运行时和已就绪选择不依赖许可", "[async][dynamic]") {
  manual_executor executor{5, 0};
  async_runtime runtime, foreign;
  auto& root = runtime.root_scope();
  auto a = make_completion(runtime).value();
  auto b = make_completion(runtime).value();
  auto other = make_completion(foreign).value();
  std::array list{a.second, b.second};
  std::array invalid{a.second, other.second};
  auto pending = root.spawn(when_all<void>(list), executor_ref{executor}).value();
  REQUIRE(executor.poll() == 1);
  auto rejected = std::move(pending).get();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().code == operation_errc::no_permit);
  CHECK(rejected.error().submission == submit_error::full);
  REQUIRE(b.first.try_set_value());
  REQUIRE(a.first.try_set_value());
  auto any = root.spawn(when_any<void>(list), executor_ref{executor}).value();
  auto bad = root.spawn(when_any<void>(invalid), executor_ref{executor}).value();
  std::span<const shared_operation<void>> empty;
  auto none = root.spawn(when_any(empty), executor_ref{executor}).value();
  auto all = root.spawn(when_all(empty), executor_ref{executor}).value();
  REQUIRE(executor.poll() == 4);
  CHECK(std::move(any).get().value() == 0);
  CHECK(std::move(bad).get().error().code == operation_errc::invalid);
  CHECK(std::move(none).get().error().code == operation_errc::invalid);
  CHECK(std::move(all).get());
}

TEST_CASE("动态等待撤回后生产者仍计入祖先作用域，历史观察可活过运行时", "[async][dynamic]") {
  manual_executor executor{1, 1};
  caors::tracking_resource resource;
  std::optional<shared_operation<int>> history;
  {
    async_runtime runtime{{resource}};
    auto& root = runtime.root_scope();
    auto child = root.make_child();
    auto pair = make_completion<int>(child).value();
    history.emplace(pair.second);
    std::array list{pair.second};
    auto waiter = child.spawn(when_all<int>(list), executor_ref{executor}).value();
    REQUIRE(executor.poll() == 1);
    root.close();
    CHECK_FALSE(make_completion<int>(child));
    child.request_cancel();
    REQUIRE(executor.poll() == 1);
    CHECK(std::move(waiter).get().error().code == operation_errc::cancelled);
    CHECK(root.active_operations() == 1);
    CHECK_FALSE(history->ready());
    REQUIRE(pair.first.try_set_value(123));
    CHECK(runtime.drained());
  }
  CHECK(**history->try_get() == 123);
  CHECK(resource.statistics().bytes_in_use > 0);
  history.reset();
  CHECK(resource.statistics().bytes_in_use == 0);
}
} // namespace

#if CAORS_HAS_BACKGROUND_THREADS
namespace {
TEST_CASE("共享组合等待竞争撤回及多个终态只投递一次", "[async][dynamic]") {
  for (int round = 0; round < 32; ++round) {
    manual_executor executor{1, 1};
    async_runtime runtime;
    auto left = make_completion(runtime).value();
    auto right = make_completion(runtime).value();
    std::array list{left.second, right.second};
    auto waiter = runtime.root_scope().spawn(when_any<void>(list), executor_ref{executor}).value();
    REQUIRE(executor.poll() == 1);
    std::barrier gate{3};
    {
      std::jthread a{[&] {
        gate.arrive_and_wait();
        left.first.try_set_value();
      }};
      std::jthread b{[&] {
        gate.arrive_and_wait();
        right.first.try_set_cancelled();
      }};
      gate.arrive_and_wait();
      (void)waiter.request_cancel();
      executor.poll();
    }
    executor.poll();
    REQUIRE(waiter.ready());
    auto outcome = std::move(waiter).get();
    if (outcome)
      CHECK(*outcome < list.size());
    else
      CHECK(outcome.error().code == operation_errc::cancelled);
    CHECK(runtime.drained());
    CHECK(executor.poll() == 0);
  }
}
} // namespace
#endif
