// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>

#include <array>

namespace {
using namespace caors;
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

TEST_CASE("第三方执行器兑现其关闭前已预留的席位", "[execution.permit]") {
  struct executor {
    struct reservation {
      continuation_permit backing;
      void post(work_item&& item) noexcept {
        if (!backing.try_post(std::move(item)))
          std::terminate();
      }
      void release() noexcept { backing.reset(); }
    } slot;
    manual_executor queue{0, 1};
    caors::result<void, submit_error> try_post(work_item&& item) noexcept {
      return queue.try_post(std::move(item));
    }
    caors::result<continuation_permit, submit_error> reserve_continuation() noexcept {
      auto p = queue.reserve_continuation();
      if (!p)
        return caors::unexpected{p.error()};
      slot.backing = std::move(*p);
      return continuation_permit::adopt(slot);
    }
  } adapter;
  executor_ref ref{adapter};
  int count{};
  work_item work{[&]() noexcept { ++count; }};
  CHECK(ref.try_post(std::move(work)).error() == submit_error::full);
  CHECK(work);
  auto permit = ref.reserve_continuation();
  REQUIRE(permit);
  adapter.queue.close();
  CHECK(adapter.queue.state() == executor_state::draining);
  REQUIRE(permit->try_post(std::move(work)));
  CHECK_FALSE(work);
  REQUIRE(adapter.queue.poll() == 1);
  CHECK(count == 1);
  CHECK(adapter.queue.state() == executor_state::stopped);
}

TEST_CASE("Lane 创建拒绝非法参数，扩展后已有地址及独立容量仍有效", "[execution.lane]") {
  manual_executor host{1, 0};
  CHECK_FALSE(host.create_lane({1, 0, 0, 1}));
  CHECK_FALSE(host.create_lane({1, 0, 1, 0}));
  auto original = host.create_lane({1, 0, 1, 1});
  REQUIRE(original);
  for (int i = 0; i < 32; ++i)
    REQUIRE(host.create_lane({1, 0, 1, 1}));
  int calls = 0;
  auto inc = [&]() noexcept { ++calls; };
  REQUIRE((*original)->try_post(work_item{inc}));
  work_item retained{inc};
  CHECK_FALSE((*original)->try_post(std::move(retained)));
  REQUIRE(host.try_post(std::move(retained)));
  REQUIRE(host.poll_n(1) == 1);
  CHECK(calls == 1);
  (*original)->close();
  host.close();
  REQUIRE(host.poll_n(1) == 1);
  CHECK(calls == 2);
  CHECK((*original)->state() == executor_state::stopped);
}

} // namespace
