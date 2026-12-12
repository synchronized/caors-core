// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>

#include <barrier>
#include <chrono>
#include <thread>

namespace {
using namespace caors::execution;

static_assert(!std::is_constructible_v<work_item, decltype([] {})>);
static_assert(std::is_nothrow_invocable_v<work_item&>);
static_assert(!std::is_copy_constructible_v<continuation_permit>);

TEST_CASE("手动 Lane 按加权机会分配轮次，关闭一个队列仍可兑现其许可", "[execution.lane]") {
  manual_executor host{8, 0};
  auto lane = host.create_lane({8, 1, 1, 2});
  REQUIRE(lane);
  auto reserved = (*lane)->reserve_continuation();
  REQUIRE(reserved);
  std::array<int, 7> order{};
  std::size_t used{};
  for (int i = 0; i < 3; ++i) {
    REQUIRE(host.try_post(work_item{[&]() noexcept { order[used++] = 0; }}));
    REQUIRE((*lane)->try_post(work_item{[&]() noexcept { order[used++] = 1; }}));
  }
  (*lane)->close();
  REQUIRE(reserved->try_post(work_item{[&]() noexcept { order[used++] = 1; }}));
  host.close();
  REQUIRE(host.poll() == 7);
  CHECK(order == std::array{0, 1, 1, 0, 1, 1, 0});
  CHECK(host.state() == executor_state::stopped);
  CHECK((*lane)->state() == executor_state::stopped);
}
TEST_CASE("持续席位合并运行中唤醒，关闭后兑现并排空", "[execution.driver]") {
  manual_executor q{0, 0};
  driver_slot slot;
  int rounds{};
  bool accepted{};
  driver_callback cb{[&]() noexcept {
    ++rounds;
    if (rounds == 1) {
      accepted = slot.request_schedule() && slot.request_schedule();
      return driver_action::idle;
    }
    return driver_action::stop;
  }};
  auto driver = driver_executor_ref{q}.reserve_driver(std::move(cb));
  REQUIRE(driver);
  slot = std::move(*driver);
  q.close();
  CHECK(q.state() == executor_state::draining);
  REQUIRE(slot.request_schedule());
  REQUIRE(slot.request_schedule());
  REQUIRE(q.poll() == 1);
  REQUIRE(accepted);
  REQUIRE(q.poll() == 1);
  CHECK(rounds == 2);
  CHECK_FALSE(slot.request_schedule());
  CHECK(q.state() == executor_state::stopped);
}
TEST_CASE("第三方已预留席位只兑现或归还一次", "[execution.permit]") {
  struct reservation {
    int released{};
    work_item queued;
    void post(work_item&& item) noexcept { queued = std::move(item); }
    void release() noexcept { ++released; }
  } reserved;
  auto permit = continuation_permit::adopt(reserved);
  CHECK(permit.try_post(work_item{}).error() == submit_error::invalid);
  int n{};
  REQUIRE(permit.try_post(work_item{[&]() noexcept { ++n; }}));
  REQUIRE(reserved.queued);
  reserved.queued();
  permit.reset();
  CHECK(n == 1);
  CHECK(reserved.released == 0);
  {
    auto abandoned = continuation_permit::adopt(reserved);
  }
  CHECK(reserved.released == 1);
}

TEST_CASE("队列满时保留原任务，重试成功后只在下一轮执行") {
  manual_executor owner{1, 0};
  const executor_ref executor{owner};
  int calls = 0;
  work_item retry{[&]() noexcept { ++calls; }};
  bool posted = false;
  std::size_t nested = 1;
  work_item first{[&]() noexcept {
    posted = executor.try_post(std::move(retry)).succeeded();
    nested = owner.poll();
  }};
  REQUIRE(executor.try_post(std::move(first)));
  REQUIRE_FALSE(first);
  REQUIRE(executor.try_post(std::move(retry)).error() == submit_error::full);
  REQUIRE(retry);
  CHECK(calls == 0);
  CHECK(owner.poll_for(std::chrono::seconds{0}) == 0);
  CHECK(owner.poll() == 1);
  CHECK(posted);
  CHECK(nested == 0);
  CHECK_FALSE(retry);
  CHECK(calls == 0);
  CHECK(owner.poll_n(0) == 0);
  CHECK(owner.poll_for(std::chrono::seconds{5}) == 1);
  CHECK(calls == 1);
}

TEST_CASE("普通队列满且已关闭时，预留的续体仍按投递顺序执行") {
  manual_executor owner{1, 1};
  const executor_ref executor{owner};
  auto permit = executor.reserve_continuation();
  REQUIRE(permit);
  CHECK(executor.reserve_continuation().error() == submit_error::full);
  int trace = 0;
  REQUIRE(executor.try_post(work_item{[&]() noexcept { trace = 1; }}));
  owner.close();
  owner.close();
  REQUIRE(owner.state() == executor_state::draining);
  work_item continuation{[&]() noexcept { trace = trace * 10 + 2; }};
  REQUIRE(executor.try_post(std::move(continuation)).error() == submit_error::closed);
  REQUIRE(continuation);
  REQUIRE(executor.reserve_continuation().error() == submit_error::closed);
  REQUIRE(permit->try_post(work_item{}).error() == submit_error::invalid);
  REQUIRE(permit->try_post(std::move(continuation)));
  work_item duplicate{[]() noexcept {}};
  CHECK(permit->try_post(std::move(duplicate)).error() == submit_error::invalid);
  CHECK(duplicate);
  CHECK(owner.poll_n(1) == 1);
  CHECK(trace == 1);
  CHECK(owner.state() == executor_state::draining);
  CHECK(owner.poll() == 1);
  CHECK(trace == 12);
  CHECK(owner.state() == executor_state::stopped);
}

TEST_CASE("移动许可归还原席位，外部生产者放弃最后的许可后排空") {
  manual_executor a{0, 1};
  manual_executor b{0, 1};
  auto first = a.reserve_continuation();
  auto second = b.reserve_continuation();
  REQUIRE(first);
  REQUIRE(second);
  *first = std::move(*second);
  REQUIRE(a.reserve_continuation());
  b.close();
  CHECK(b.poll() == 0);
  CHECK(b.state() == executor_state::draining);
  std::jthread producer{[permit = std::move(*first)]() mutable { permit.reset(); }};
  producer.join();
  CHECK(b.state() == executor_state::stopped);
}

TEST_CASE("关闭与外部续体提交竞争时，执行中的回调阻止提前停止") {
  manual_executor owner{0, 1};
  auto permit = owner.reserve_continuation();
  REQUIRE(permit);
  std::barrier race{2};
  std::barrier running{2};
  std::barrier finish{2};
  bool posted = false;
  std::jthread producer{[&] {
    work_item item{[&]() noexcept {
      running.arrive_and_wait();
      finish.arrive_and_wait();
    }};
    race.arrive_and_wait();
    posted = permit->try_post(std::move(item)).succeeded();
  }};
  race.arrive_and_wait();
  owner.close();
  producer.join();
  REQUIRE(posted);
  std::size_t executed = 0;
  std::jthread driver{[&] { executed = owner.poll(); }};
  running.arrive_and_wait();
  CHECK(owner.state() == executor_state::draining);
  CHECK(owner.poll() == 0);
  finish.arrive_and_wait();
  driver.join();
  CHECK(executed == 1);
  CHECK(owner.state() == executor_state::stopped);
}

TEST_CASE("跨执行器的既有工作在目标关闭后仍能投递预留的续体") {
  manual_executor source{1, 0};
  manual_executor target{1, 1};
  auto reserved = executor_ref{target}.reserve_continuation();
  REQUIRE(reserved);
  int completed = 0;
  bool posted = false;
  REQUIRE(source.try_post(work_item{[&, permit = std::move(*reserved)]() mutable noexcept {
    posted = permit.try_post(work_item{[&]() noexcept { ++completed; }}).succeeded();
  }}));
  target.close();
  source.close();
  CHECK(target.poll() == 0);
  CHECK(target.state() == executor_state::draining);
  CHECK(source.poll() == 1);
  CHECK(posted);
  CHECK(source.state() == executor_state::stopped);
  CHECK(target.poll() == 1);
  CHECK(target.state() == executor_state::stopped);
  CHECK(completed == 1);
}

TEST_CASE("接纳后移动内联回调时关闭，执行器仍等待该任务发布并完成") {
  manual_executor owner{1, 0};
  struct observations {
    manual_executor& executor;
    bool close_on_move{};
    executor_state during_move{};
    int calls{};
  } state{owner};
  struct callback {
    observations& state;
    explicit callback(observations& state) noexcept : state(state) {}
    callback(callback&& other) noexcept : state(other.state) {
      if (std::exchange(state.close_on_move, false)) {
        state.executor.close();
        state.during_move = state.executor.state();
      }
    }
    void operator()() noexcept { ++state.calls; }
  };
  work_item next{callback{state}};
  state.close_on_move = true;
  REQUIRE(owner.try_post(std::move(next)));
  CHECK(state.during_move == executor_state::draining);
  CHECK(owner.poll() == 1);
  CHECK(state.calls == 1);
  CHECK(owner.state() == executor_state::stopped);
}

TEST_CASE("扩容期间可以关闭，关闭后仅先前预留的续体可兑现", "[p05]") {
  struct closing_resource final : std::pmr::memory_resource {
    manual_executor* close_on_allocate{};
    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
      if (auto* executor = std::exchange(close_on_allocate, nullptr))
        executor->close();
      return std::pmr::new_delete_resource()->allocate(bytes, alignment);
    }
    void do_deallocate(void* p, std::size_t bytes, std::size_t alignment) override {
      std::pmr::new_delete_resource()->deallocate(p, bytes, alignment);
    }
    bool do_is_equal(const memory_resource& other) const noexcept override {
      return this == &other;
    }
  } resource;
  manual_executor home{0, continuation_slots::growing(1), resource};
  auto first = home.reserve_continuation();
  REQUIRE(first);
  resource.close_on_allocate = &home;
  auto late = home.reserve_continuation();
  REQUIRE_FALSE(late);
  CHECK(late.error() == submit_error::closed);
  CHECK(home.state() == executor_state::draining);
  int ran{};
  REQUIRE(first->try_post(work_item{[&ran]() noexcept { ++ran; }}));
  CHECK(home.poll() == 1);
  CHECK(ran == 1);
  CHECK(home.state() == executor_state::stopped);
}
} // namespace
