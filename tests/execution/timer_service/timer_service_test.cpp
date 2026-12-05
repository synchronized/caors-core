// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/timer_service.h"

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <future>

namespace {
using namespace caors::execution;
using namespace std::chrono_literals;
using clock_type = timer_service::clock;
} // namespace

TEST_CASE("定时取消回调复用已预留的席位，提交失败保留两个回调") {
  manual_executor queue{0, 1}, full{0, 0};
  timer_service timers{1};
  int expired{}, cancelled{};
  work_item fire{[&]() noexcept { ++expired; }}, stop{[&]() noexcept { ++cancelled; }};
  auto deadline = (clock_type::time_point::max)();
  CHECK_FALSE(timers.schedule_at(deadline, executor_ref{full}, std::move(fire), std::move(stop)));
  REQUIRE(fire);
  REQUIRE(stop);
  auto h = timers.schedule_at(deadline, executor_ref{queue}, std::move(fire), std::move(stop));
  REQUIRE(h);
  queue.close();
  REQUIRE(timers.cancel(*h));
  CHECK(cancelled == 0);
  timers.close();
  CHECK(queue.poll() == 1);
  CHECK(cancelled == 1);
  CHECK(expired == 0);
}

TEST_CASE("取消仅命中原服务当前的定时任务，归还两层席位") {
  manual_executor queue{0, 2};
  timer_service timers{3}, other{1};
  int calls{};
  auto schedule = [&](int seconds) {
    return timers.schedule_at(clock_type::now() + std::chrono::hours{1} +
                                  std::chrono::seconds{seconds},
                              executor_ref{queue}, work_item{[&]() noexcept { ++calls; }});
  };
  auto first = schedule(0);
  auto later = schedule(5);
  REQUIRE(first);
  REQUIRE(later);
  CHECK_FALSE(other.cancel(*later));
  CHECK_FALSE(timers.cancel({}));
  CHECK(timers.cancel(*later));
  auto reused = schedule(10);
  REQUIRE(reused);
  CHECK_FALSE(timers.cancel(*later));
  CHECK(timers.cancel(*first));
  CHECK_FALSE(timers.cancel(*first));
  queue.close();
  CHECK(queue.state() == executor_state::draining);
  timers.close();
  CHECK_FALSE(timers.cancel(*reused));
  CHECK(queue.state() == executor_state::stopped);
  CHECK(queue.poll() == 0);
  CHECK(calls == 0);
}

TEST_CASE("定时服务或目标拒绝接纳时保留工作项") {
  manual_executor queue{0, 1}, no_permits{1, 0};
  timer_service timers{1};
  const auto future = clock_type::time_point::max();
  work_item item{[]() noexcept {}};
  auto submit = [&](manual_executor& target) {
    return timers.schedule_at(future, executor_ref{target}, std::move(item));
  };
  CHECK(submit(no_permits).error() == submit_error::full);
  REQUIRE(item);
  no_permits.close();
  CHECK(submit(no_permits).error() == submit_error::closed);
  REQUIRE(item);
  auto held = timers.schedule_at(future, executor_ref{queue}, work_item{[]() noexcept {}});
  REQUIRE(held);
  CHECK(submit(queue).error() == submit_error::full);
  REQUIRE(item);
  REQUIRE(timers.cancel(*held));
  timers.close();
  CHECK(submit(queue).error() == submit_error::closed);
  REQUIRE(item);
  CHECK(timers.schedule_at(future, executor_ref{queue}, {}).error() == submit_error::invalid);
}

TEST_CASE("预留目标续体时允许重入关闭，失败归还工作项和许可") {
  struct closing_target {
    timer_service& timers;
    manual_executor& queue;
    caors::result<continuation_permit, submit_error> reserve_continuation() noexcept {
      auto permit = queue.reserve_continuation();
      timers.close();
      return permit;
    }
    caors::result<void, submit_error> try_post(work_item&& item) noexcept {
      return queue.try_post(std::move(item));
    }
  };
  manual_executor queue{0, 1};
  timer_service timers{1};
  closing_target target{timers, queue};
  int calls{};
  work_item item{[&]() noexcept { ++calls; }};
  const auto submitted =
      timers.schedule_at(clock_type::now(), executor_ref{target}, std::move(item));
  REQUIRE_FALSE(submitted);
  CHECK(submitted.error() == submit_error::closed);
  REQUIRE(item);
  item();
  CHECK(calls == 1);
  queue.close();
  CHECK(queue.state() == executor_state::stopped);
}

TEST_CASE("原生定时线程响应更早的截止时间，目标关闭后仍兑现许可") {
  std::promise<clock_type::time_point> completed;
  auto ready = completed.get_future();
  thread_pool pool{{.worker_count = 1, .queue_capacity = 0, .continuation_capacity = 2}};
  timer_service timers{2};
  auto distant =
      timers.schedule_at(clock_type::now() + 1h, executor_ref{pool}, work_item{[]() noexcept {}});
  REQUIRE(distant);
  const auto deadline = clock_type::now() + 10ms;
  auto early =
      timers.schedule_at(deadline, executor_ref{pool},
                         work_item{[&]() noexcept { completed.set_value(clock_type::now()); }});
  REQUIRE(early);
  pool.close();
  REQUIRE(ready.wait_for(3s) == std::future_status::ready);
  CHECK(ready.get() >= deadline);
  CHECK_FALSE(timers.cancel(*early));
  REQUIRE(timers.cancel(*distant));
  REQUIRE(pool.join());
}

TEST_CASE("到期与取消争用时，目标恰好执行取消未胜出的任务") {
  constexpr std::size_t count = 128;
  manual_executor queue{0, count};
  std::array<bool, count> cancelled{};
  std::array<int, count> calls{};
  {
    timer_service timers{count};
    for (std::size_t i = 0; i < count; ++i) {
      auto handle = timers.schedule_at(clock_type::now(), executor_ref{queue},
                                       work_item{[&, i]() noexcept { ++calls[i]; }});
      REQUIRE(handle);
      cancelled[i] = timers.cancel(*handle);
    }
  }
  queue.close();
  queue.poll();
  for (std::size_t i = 0; i < count; ++i)
    CHECK(calls[i] == (cancelled[i] ? 0 : 1));
  CHECK(queue.state() == executor_state::stopped);
}

TEST_CASE("容量为一的定时服务允许回调立即安排下一次定时任务") {
  std::promise<bool> finished;
  auto ready = finished.get_future();
  thread_pool pool{{.worker_count = 1, .queue_capacity = 0, .continuation_capacity = 1}};
  timer_service timers{1};
  const auto first = timers.schedule_at(
      clock_type::now(), executor_ref{pool}, work_item{[&]() noexcept {
        auto next = timers.schedule_at(clock_type::now(), executor_ref{pool},
                                       work_item{[&]() noexcept { finished.set_value(true); }});
        if (!next)
          finished.set_value(false);
      }});
  REQUIRE(first);
  const auto status = ready.wait_for(3s);
  // 即使超时，也先结束所有可能访问 timers 或 promise 的回调。
  timers.close();
  REQUIRE(pool.join());
  REQUIRE(status == std::future_status::ready);
  CHECK(ready.get());
}
