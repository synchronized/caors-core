// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/budget.h"
#include "caors/core/byte_buffer.h"
#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>
#include <optional>

#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace {
using namespace caors;

struct budget_fixture {
  async_runtime runtime;
  manual_executor executor{8, 4};
  budget_queue queue{8, 2};
  memory_budget& budget = queue.budget();

  join_handle<budget_result> start(std::size_t bytes,
                                   budget_limit_policy policy = budget_limit_policy::reject) {
    auto handle = runtime.root_scope().spawn(queue.acquire(bytes, policy), executor_ref{executor});
    REQUIRE(handle);
    return std::move(*handle);
  }
};

void expect_error(join_handle<budget_result>& handle, budget_wait_error reason) {
  REQUIRE(handle.ready());
  auto outcome = std::move(handle).get();
  REQUIRE_FALSE(outcome);
  CHECK(outcome.error() == reason);
}

TEST_CASE_METHOD(budget_fixture, "预算队首阻塞、容量与撤回后立即授予", "[async][budget]") {
  auto held = budget.try_reserve(6);
  auto first = start(5);
  auto second = start(2);
  auto full = start(1);
  auto oversized = start(9);
  REQUIRE(executor.poll() == 4);
  expect_error(full, budget_wait_error::full);
  expect_error(oversized, budget_wait_error::oversized);
  CHECK_FALSE(second.ready());
  CHECK(budget.used() == 6);
  REQUIRE(first.request_cancel());
  CHECK(budget.used() == 8);
  CHECK_FALSE(second.ready());
  queue.close();
  REQUIRE(second.request_cancel());
  REQUIRE(executor.poll() == 2);
  expect_error(first, budget_wait_error::cancelled);
  auto grant = std::move(second).get();
  REQUIRE(grant);
  CHECK(grant->size() == 2);
  CHECK(budget.used() == 8);
}

TEST_CASE_METHOD(budget_fixture, "降额淘汰非队首超限申请，升额授予，其余等待随关闭排空",
                 "[async][budget]") {
  auto held = budget.try_reserve(8);
  auto first = start(3);
  auto second = start(8);
  REQUIRE(executor.poll() == 2);
  budget.set_limit(4);
  REQUIRE(executor.poll() == 1);
  expect_error(second, budget_wait_error::oversized);
  auto third = start(2);
  REQUIRE(executor.poll() == 1);
  budget.set_limit(11);
  CHECK(budget.used() == 11);
  auto last = start(1);
  executor.close();
  queue.close();
  queue.close();
  REQUIRE(executor.poll() == 3);
  expect_error(third, budget_wait_error::closed);
  expect_error(last, budget_wait_error::closed);
  {
    auto granted = std::move(first).get();
    REQUIRE(granted);
    CHECK(granted->size() == 3);
  }
  CHECK(budget.used() == 8);
  CHECK(executor.state() == executor_state::stopped);
}

TEST_CASE_METHOD(budget_fixture, "未领取的凭证在实际完成后归还并唤醒下一项", "[async][budget]") {
  auto held = budget.try_reserve(8);
  std::optional abandoned{start(8)};
  auto next = start(8);
  REQUIRE(executor.poll() == 2);
  held = {};
  CHECK(budget.used() == 8);
  CHECK_FALSE(abandoned->ready());
  abandoned.reset();
  REQUIRE(executor.poll() == 1);
  CHECK_FALSE(next.ready());
  CHECK(budget.used() == 8);
  REQUIRE(executor.poll() == 1);
  REQUIRE(next.ready());
  REQUIRE(std::move(next).get());
  CHECK(budget.used() == 0);
}

TEST_CASE_METHOD(budget_fixture, "等待容量与执行器许可分别耗尽，立即申请无需许可",
                 "[async][budget]") {
  manual_executor limited{3, 0};
  auto held = budget.try_reserve(8);
  budget_queue immediate{1, 0};
  auto other = immediate.budget().try_reserve(1);
  auto& scope = runtime.root_scope();
  auto a = scope.spawn(queue.acquire(1), executor_ref{limited});
  auto b = scope.spawn(immediate.acquire(1), executor_ref{limited});
  auto c = scope.spawn(queue.acquire(0), executor_ref{limited});
  REQUIRE(a);
  REQUIRE(b);
  REQUIRE(c);
  REQUIRE(limited.poll() == 3);
  expect_error(*a, budget_wait_error::no_permit);
  expect_error(*b, budget_wait_error::full);
  REQUIRE(std::move(*c).get());
}

TEST_CASE_METHOD(budget_fixture, "已挂起和未启动的任务可活过队列", "[async][budget]") {
  auto short_queue = std::make_unique<budget_queue>(1, 2);
  auto held = short_queue->budget().try_reserve(1);
  auto& scope = runtime.root_scope();
  auto a = scope.spawn(short_queue->acquire(1), executor_ref{executor});
  REQUIRE(a);
  REQUIRE(executor.poll() == 1);
  auto lazy = short_queue->acquire(1);
  short_queue.reset();
  auto b = scope.spawn(std::move(lazy), executor_ref{executor});
  REQUIRE(b);
  REQUIRE(executor.poll() == 2);
  expect_error(*a, budget_wait_error::closed);
  expect_error(*b, budget_wait_error::closed);
  CHECK(held.size() == 1);
}

task<budget_result> await_bytes(budget_queue& queue) { co_return co_await queue.acquire(8); }

TEST_CASE_METHOD(budget_fixture, "降额后最后一份共享切片释放才唤醒预算子任务", "[async][budget]") {
  budget.set_limit(32);
  shared_byte_buffer last;
  {
    byte_buffer buffer{budget};
    buffer.reserve(32);
    buffer.resize(2);
    auto frozen = std::move(buffer).freeze();
    REQUIRE(frozen);
    last = frozen->slice(1, 1).value();
  }
  auto child = runtime.root_scope().spawn(await_bytes(queue), executor_ref{executor});
  REQUIRE(child);
  REQUIRE(executor.poll() == 1);
  budget.set_limit(8);
  CHECK(budget.snapshot().overcommitted);
  CHECK(executor.poll() == 0);
  last = {};
  CHECK(budget.used() == 8);
  REQUIRE(executor.poll() == 1);
  REQUIRE(child->ready());
  auto outcome = std::move(*child).get();
  REQUIRE(outcome);
  CHECK(outcome->size() == 8);
}

TEST_CASE_METHOD(budget_fixture, "作用域取消可在执行器关闭后撤回全部等待", "[async][budget]") {
  auto held = budget.try_reserve(8);
  auto first = start(8);
  auto second = start(1);
  REQUIRE(executor.poll() == 2);
  executor.close();
  runtime.close();
  runtime.request_cancel();
  REQUIRE(executor.poll() == 2);
  expect_error(first, budget_wait_error::cancelled);
  expect_error(second, budget_wait_error::cancelled);
  CHECK(runtime.drained());
  CHECK(budget.used() == 8);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("预算归还、关闭和取消并发只产生一次终态", "[async][budget]") {
  for (int i = 0; i < 64; ++i) {
    budget_fixture f;
    auto held = f.budget.try_reserve(8);
    auto waiting = f.start(8);
    REQUIRE(f.executor.poll() == 1);
    std::barrier gate{3};
    {
      std::jthread release{[&] {
        gate.arrive_and_wait();
        held = {};
      }};
      std::jthread cancel{[&] {
        gate.arrive_and_wait();
        (void)waiting.request_cancel();
      }};
      gate.arrive_and_wait();
      f.queue.close();
    }
    REQUIRE(f.executor.poll() == 1);
    {
      auto outcome = std::move(waiting).get();
      if (outcome)
        CHECK(outcome->size() == 8);
      else
        CHECK((outcome.error() == budget_wait_error::closed ||
               outcome.error() == budget_wait_error::cancelled));
    }
    CHECK(f.budget.used() == 0);
    CHECK(f.executor.poll() == 0);
  }
}
#endif
} // namespace

TEST_CASE_METHOD(budget_fixture, "等待增额保留队首，降额只淘汰默认策略的超限请求",
                 "[async][budget]") {
  auto head = start(10, budget_limit_policy::wait_for_growth);
  auto next = start(4);
  auto excess = start(12, budget_limit_policy::wait_for_growth);
  REQUIRE(executor.poll() == 3);
  expect_error(excess, budget_wait_error::full);
  CHECK(budget.used() == 0);
  budget.set_limit(3);
  REQUIRE(executor.poll() == 1);
  expect_error(next, budget_wait_error::oversized);
  REQUIRE_FALSE(head.ready());
  budget.set_limit(10);
  CHECK(budget.used() == 10);
  REQUIRE(executor.poll() == 1);
  {
    auto value = std::move(head).get();
    REQUIRE(value);
    CHECK(value->size() == 10);
  }
  CHECK(budget.used() == 0);
}

TEST_CASE_METHOD(budget_fixture, "取消增额等待后推进下一项，关闭终结剩余超限请求",
                 "[async][budget]") {
  auto head = start(9, budget_limit_policy::wait_for_growth);
  auto second = start(2);
  REQUIRE(executor.poll() == 2);
  REQUIRE(head.request_cancel());
  CHECK(budget.used() == 2);
  auto last = start(10, budget_limit_policy::wait_for_growth);
  REQUIRE(executor.poll() == 3);
  expect_error(head, budget_wait_error::cancelled);
  REQUIRE(std::move(second).get());
  queue.close();
  REQUIRE(executor.poll() == 1);
  expect_error(last, budget_wait_error::closed);
  CHECK(budget.used() == 0);
}
