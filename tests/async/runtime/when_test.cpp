// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/as_result.h"
#include "caors/async/completion.h"
#include "caors/async/when.h"
#include "caors/execution/manual_executor.h"
#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace {
using namespace caors::async;
using namespace caors::execution;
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
