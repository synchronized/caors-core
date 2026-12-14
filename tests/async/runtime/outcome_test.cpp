// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/budget.h"
#include "caors/async/completion.h"
#include "caors/core/byte_writer.h"
#include "caors/execution/manual_executor.h"
#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace {
using namespace caors;
using token = memory_budget::reservation;
static_assert(!std::is_copy_constructible_v<unique_operation<token>>);
static_assert(
    !std::is_copy_constructible_v<decltype(std::declval<unique_operation<token>>().observe())>);

template <class T> task<async_outcome<T>> consume(unique_operation<T> operation) {
  co_return co_await std::move(operation).observe();
}

task<async_outcome<void>> watch(shared_operation<void> operation) {
  co_return co_await operation.observe();
}

TEST_CASE("共享观察撤回中间和尾部后仍可追加，登记与发布不分配", "[async][outcome]") {
  tracking_resource resource{&default_resource()};
  async_runtime runtime{{resource}};
  manual_executor executor{4, 4};
  auto pair = make_completion(runtime).value();
  auto start = [&] {
    return runtime.root_scope().spawn(watch(pair.second), executor_ref{executor}).value();
  };
  auto first = start();
  auto middle = start();
  auto tail = start();
  const auto before = resource.statistics().allocation_count;
  REQUIRE(executor.poll() == 3);
  REQUIRE(middle.request_cancel());
  REQUIRE(tail.request_cancel());
  REQUIRE(executor.poll() == 2);
  CHECK(resource.statistics().allocation_count == before);
  for (auto* handle : {&middle, &tail}) {
    auto result = std::move(*handle).try_get();
    REQUIRE(result);
    REQUIRE_FALSE(*result);
    CHECK(result->error().code == operation_errc::cancelled);
  }
  auto last = start();
  const auto after = resource.statistics().allocation_count;
  REQUIRE(executor.poll() == 1);
  executor.close();
  REQUIRE(pair.first.try_set_value());
  REQUIRE(executor.poll_n(1) == 1);
  CHECK(first.ready());
  CHECK_FALSE(last.ready());
  REQUIRE(executor.poll() == 1);
  CHECK(resource.statistics().allocation_count == after);
  for (auto* handle : {&first, &last}) {
    auto result = std::move(*handle).try_get();
    REQUIRE(result);
    REQUIRE(*result);
  }
  CHECK(runtime.drained());
}

task<async_outcome<int>> join_once(join_handle<int> handle) {
  co_return co_await std::move(handle).observe();
}

task<int> answer() { co_return 42; }

TEST_CASE("非抛出观察区分未完成、已消费和业务失败", "[async][outcome]") {
  async_runtime runtime;
  manual_executor executor{2, 2};
  auto handle = runtime.root_scope().spawn(answer(), executor_ref{executor}).value();
  auto pending = std::move(handle).try_get();
  REQUIRE_FALSE(pending);
  CHECK(pending.error().code == operation_errc::pending);
  auto observer = runtime.root_scope().spawn(join_once(std::move(handle)), executor_ref{executor});
  REQUIRE(observer);
  CHECK(executor.poll() == 2);
  auto joined = std::move(*observer).try_get();
  REQUIRE(joined);
  REQUIRE(*joined);
  CHECK(**joined == 42);
  auto invalid = std::move(*observer).try_get();
  REQUIRE_FALSE(invalid);
  CHECK(invalid.error().code == operation_errc::invalid);

  auto pair = make_unique_completion<result<int>>(runtime).value();
  REQUIRE(pair.first.try_set_value(result<int>{caors::unexpected{error{errc::cancelled}}}));
  auto outcome = std::move(pair.second).try_get();
  REQUIRE(outcome);
  REQUIRE_FALSE(*outcome);
  CHECK(outcome->error() == error{errc::cancelled});
}

TEST_CASE("共享观察保留结果并报告许可不足、外部取消和异常", "[async][outcome]") {
  async_runtime runtime;
  manual_executor executor{1, 0};
  auto pair = make_completion(runtime).value();
  auto observer = runtime.root_scope().spawn(watch(pair.second), executor_ref{executor});
  REQUIRE(observer);
  REQUIRE(executor.poll() == 1);
  auto outcome = std::move(*observer).try_get();
  REQUIRE(outcome);
  REQUIRE_FALSE(*outcome);
  CHECK(outcome->error().code == operation_errc::no_permit);
  REQUIRE(pair.first.try_set_cancelled());
  CHECK(pair.second.try_get().error().code == operation_errc::cancelled);

  auto values = make_completion<int>(runtime).value();
  REQUIRE(values.first.try_set_value(7));
  auto first = values.second.try_get();
  auto second = values.second.try_get();
  REQUIRE(first);
  REQUIRE(second);
  CHECK(*first == *second);
  CHECK(**first == 7);
#if CAORS_HAS_EXCEPTIONS
  auto failed = make_unique_completion<int>(runtime).value();
  auto cause = std::make_exception_ptr(std::runtime_error{"failed"});
  REQUIRE(failed.first.try_set_exception(cause));
  auto failure = std::move(failed.second).try_get();
  REQUIRE_FALSE(failure);
  CHECK(failure.error().code == operation_errc::exception);
  CHECK(failure.error().exception == cause);
#endif
}

TEST_CASE("异步额度经外部完成源唯一交付，关闭后兑现原许可", "[async][outcome]") {
  async_runtime runtime;
  manual_executor executor{2, 1};
  budget_queue queue{8, 1};
  auto pair = make_unique_completion<token>(runtime).value();
  auto& scope = runtime.root_scope();
  auto waiter = scope.spawn(consume(std::move(pair.second)), executor_ref{executor}).value();
  auto request = scope.spawn(queue.acquire(8), executor_ref{executor}).value();
  REQUIRE(executor.poll() == 2);
  auto grant = std::move(request).try_get();
  REQUIRE(grant);
  REQUIRE(*grant);
  runtime.close();
  executor.close();
  REQUIRE(pair.first.try_set_value(std::move(**grant)));
  CHECK_FALSE(pair.first.try_set_cancelled());
  REQUIRE(waiter.request_cancel());
  REQUIRE(executor.poll() == 1);
  {
    auto result = std::move(waiter).try_get();
    REQUIRE(result);
    REQUIRE(*result);
    CHECK((**result).size() == 8);
    CHECK(queue.budget().used() == 8);
  }
  CHECK(queue.budget().used() == 0);
  CHECK(runtime.drained());
}

TEST_CASE("撤回唯一观察后写入器由后端保活，实际终态释放未领取结果", "[async][outcome]") {
  async_runtime runtime;
  manual_executor executor{1, 1};
  memory_budget budget{8};
  auto pair = make_unique_completion<shared_byte_buffer>(runtime).value();
  auto writer = byte_writer::create(8, &budget).value();
  auto waiter =
      runtime.root_scope().spawn(consume(std::move(pair.second)), executor_ref{executor}).value();
  REQUIRE(executor.poll() == 1);
  runtime.close();
  REQUIRE(waiter.request_cancel());
  REQUIRE(executor.poll() == 1);
  auto outcome = std::move(waiter).try_get();
  REQUIRE(outcome);
  REQUIRE_FALSE(*outcome);
  CHECK(outcome->error().code == operation_errc::cancelled);
  CHECK_FALSE(runtime.drained());
  CHECK(budget.used() == 8);
  writer.writable()[0] = std::byte{1};
  REQUIRE(pair.first.try_set_value(std::move(writer).finish(1).value()));
  CHECK(runtime.drained());
  CHECK(budget.used() == 0);
}

TEST_CASE("无人等待时生产端完成立即归还凭证，放弃完成权报告取消", "[async][outcome]") {
  async_runtime runtime;
  memory_budget budget{8};
  auto source = std::move(make_unique_completion<token>(runtime).value().first);
  REQUIRE(source.try_set_value(budget.try_reserve(8)));
  CHECK(budget.used() == 0);
  auto consumer = std::move(make_unique_completion<void>(runtime).value().second);
  auto cancelled = std::move(consumer).try_get();
  REQUIRE_FALSE(cancelled);
  CHECK(cancelled.error().code == operation_errc::cancelled);
  runtime.close();
  CHECK(runtime.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("唯一交付、生产端取消和观察撤回竞争只恢复一次", "[async][outcome]") {
  for (int round = 0; round < 64; ++round) {
    async_runtime runtime;
    manual_executor executor{1, 1};
    memory_budget budget{8};
    auto pair = make_unique_completion<token>(runtime).value();
    auto waiter =
        runtime.root_scope().spawn(consume(std::move(pair.second)), executor_ref{executor}).value();
    REQUIRE(executor.poll() == 1);
    std::barrier gate{3};
    bool delivered{}, cancelled{};
    {
      std::jthread send{[&] {
        auto held = budget.try_reserve(8);
        gate.arrive_and_wait();
        delivered = pair.first.try_set_value(std::move(held));
      }};
      std::jthread stop{[&] {
        gate.arrive_and_wait();
        cancelled = pair.first.try_set_cancelled();
      }};
      gate.arrive_and_wait();
      (void)waiter.request_cancel();
      runtime.close();
    }
    CHECK(delivered != cancelled);
    REQUIRE(executor.poll() == 1);
    {
      auto outcome = std::move(waiter).try_get();
      REQUIRE(outcome);
      if (*outcome) {
        CHECK(delivered);
        CHECK((**outcome).size() == 8);
      } else
        CHECK(outcome->error().code == operation_errc::cancelled);
    }
    CHECK(budget.used() == 0);
    CHECK(runtime.drained());
    CHECK(executor.poll() == 0);
  }
}
#endif
} // namespace
