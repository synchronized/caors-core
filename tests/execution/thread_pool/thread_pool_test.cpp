// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/memory/tracking.h"
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

#include <catch2/catch_all.hpp>

#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <future>
#include <latch>
#include <thread>

namespace {
using namespace caors;

TEST_CASE("运行中跨线程唤醒不会丢失，停止释放空闲许可", "[pool.driver]") {
  thread_pool host{{.worker_count = 2, .queue_capacity = 0}};
  std::latch first{1}, allow{1}, second{1};
  std::atomic<unsigned> calls{0}, active{0}, overlap{0};
  driver_callback callback{[&]() noexcept {
    if (++active != 1)
      ++overlap;
    if (++calls == 1) {
      first.count_down();
      allow.wait();
    } else
      second.count_down();
    --active;
    return driver_action::idle;
  }};
  auto slot = host.reserve_driver(std::move(callback));
  REQUIRE(slot);
  REQUIRE(slot->request_schedule());
  first.wait();
  host.close();
  REQUIRE(slot->request_schedule());
  REQUIRE(slot->request_schedule());
  allow.count_down();
  second.wait();
  slot->stop();
  REQUIRE(host.join());
  CHECK(calls == 2);
  CHECK(overlap == 0);
}
TEST_CASE("一个 Lane 占满并发额度后其他 Lane 仍可运行", "[execution.lane]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 1}};
  auto lane = pool.create_lane({2, 0, 1, 1});
  REQUIRE(lane);
  std::latch started{1}, release{1};
  std::promise<void> independent;
  auto ready = independent.get_future();
  std::atomic<int> count{};
  REQUIRE((*lane)->try_post(work_item{[&]() noexcept {
    ++count;
    started.count_down();
    release.wait();
  }}));
  started.wait();
  const auto queued = (*lane)->try_post(work_item{[&]() noexcept { ++count; }});
  const auto posted = pool.try_post(work_item{[&]() noexcept { independent.set_value(); }});
  const auto progressed =
      posted && ready.wait_for(std::chrono::seconds{3}) == std::future_status::ready;
  const auto before_release = count.load();
  // 先放行并回收 worker，避免投递失败时断言中断导致析构永久等待。
  release.count_down();
  REQUIRE(pool.join());
  REQUIRE(queued);
  REQUIRE(posted);
  CHECK(progressed);
  CHECK(before_release == 1);
  CHECK(count == 2);
}
TEST_CASE("两个 worker 同时运行，队列满保留任务，已关闭的池仍执行预留回调", "[pool.capacity]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 1, .continuation_capacity = 1}};
  executor_ref port{pool};
  auto permit = port.reserve_continuation();
  REQUIRE(permit);
  std::latch started_a{1}, started_b{1}, finish{1};
  std::atomic<int> completed{};
  auto block = [&](std::latch& started) {
    return work_item{[&]() noexcept {
      started.count_down();
      finish.wait();
      ++completed;
    }};
  };
  REQUIRE(port.try_post(block(started_a)));
  started_a.wait();
  REQUIRE(port.try_post(block(started_b)));
  started_b.wait();
  CHECK(port.try_post(work_item{[&]() noexcept { ++completed; }}));
  work_item retry{[&]() noexcept { ++completed; }};
  auto full = port.try_post(std::move(retry));
  CHECK((!full && full.error() == submit_error::full));
  CHECK(retry);
  pool.close();
  auto closed = port.try_post(std::move(retry));
  CHECK((!closed && closed.error() == submit_error::closed));
  CHECK(port.reserve_continuation().failed());
  CHECK(permit->try_post(std::move(retry)));
  CHECK(pool.state() == executor_state::draining);
  finish.count_down();
  CHECK(pool.join());
  CHECK(completed == 4);
  CHECK(pool.state() == executor_state::stopped);
}

TEST_CASE("池外 join 等待最后一张未使用许可，本池 worker 拒绝自 join", "[pool.join]") {
  thread_pool pool{{.worker_count = 3, .queue_capacity = 1, .continuation_capacity = 1}};
  auto permit = pool.reserve_continuation();
  REQUIRE(permit);
  bool self_joined = true;
  std::latch checked{1};
  REQUIRE(pool.try_post(work_item{[&]() noexcept {
    self_joined = pool.join();
    checked.count_down();
  }}));
  checked.wait();
  CHECK_FALSE(self_joined);
  CHECK(pool.state() == executor_state::accepting);
  std::atomic<int> joined{};
  auto join = [&] {
    if (pool.join())
      ++joined;
  };
  std::jthread first{join}, second{join};
  while (pool.state() == executor_state::accepting)
    std::this_thread::yield();
  CHECK(joined == 0);
  CHECK(pool.state() == executor_state::draining);
  permit->reset();
  first.join();
  second.join();
  CHECK(joined == 2);
  CHECK(pool.join());
  CHECK(pool.state() == executor_state::stopped);
}

TEST_CASE("最后一个任务的捕获对象析构期间，池仍在排空", "[pool.destruction]") {
  thread_pool pool{{.worker_count = 1, .queue_capacity = 1}};
  std::latch in_destructor{1}, finish{1};
  int value{};
  auto deleter = [&](int*) noexcept {
    in_destructor.count_down();
    finish.wait();
  };
  std::unique_ptr<int, decltype(deleter)> payload{&value, deleter};
  REQUIRE(pool.try_post(work_item{[owned = std::move(payload)]() noexcept { (void)owned; }}));
  in_destructor.wait();
  pool.close();
  CHECK(pool.state() == executor_state::draining);
  finish.count_down();
  CHECK(pool.join());
  CHECK(pool.state() == executor_state::stopped);
}

TEST_CASE("接纳普通任务后即使在移动捕获时关闭也不会丢失", "[pool.publication]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 1}};
  struct gate {
    std::latch moving{1};
    std::latch resume{1};
    bool armed{};
    int calls{};
  } shared;
  struct callback {
    gate& sync;
    explicit callback(gate& state) noexcept : sync(state) {}
    callback(callback&& other) noexcept : sync(other.sync) {
      if (std::exchange(sync.armed, false)) {
        sync.moving.count_down();
        sync.resume.wait();
      }
    }
    void operator()() noexcept { ++sync.calls; }
  };
  work_item item{callback{shared}};
  shared.armed = true;
  bool posted = false;
  std::jthread producer{[&] { posted = pool.try_post(std::move(item)).ok(); }};
  shared.moving.wait();
  pool.close();
  CHECK(pool.state() == executor_state::draining);
  shared.resume.count_down();
  producer.join();
  CHECK(posted);
  CHECK(pool.join());
  CHECK(shared.calls == 1);
}

TEST_CASE("手动执行器与线程池均关闭后，双向交付已预留的续体", "[pool.continuation]") {
  manual_executor main{1, 1};
  thread_pool pool{{.worker_count = 1, .queue_capacity = 0, .continuation_capacity = 1}};
  auto to_pool = executor_ref{pool}.reserve_continuation();
  auto to_main = executor_ref{main}.reserve_continuation();
  REQUIRE(to_pool);
  REQUIRE(to_main);
  int calls = 0;
  bool returned = false;
  main.close();
  pool.close();
  REQUIRE(to_pool->try_post(work_item{[&, back = std::move(*to_main)]() mutable noexcept {
    returned = back.try_post(work_item{[&]() noexcept { ++calls; }}).ok();
  }}));
  CHECK(pool.join());
  CHECK(returned);
  CHECK(main.state() == executor_state::draining);
  CHECK(main.poll() == 1);
  CHECK(calls == 1);
  CHECK(main.state() == executor_state::stopped);
}

TEST_CASE("并发生产者在有界队列上重试，每项任务只执行一次", "[pool.contention]") {
  std::array<std::atomic<int>, 160> hits{};
  std::atomic<bool> lost{};
  caors::tracking_resource resource;
  {
    thread_pool pool{
        {.worker_count = 4, .queue_capacity = 2, .thread_name = "caors-p08", .resource = resource}};
    const auto initial = resource.statistics().allocation_count;
    {
      constexpr std::size_t producer_count = 4;
      std::array<std::jthread, producer_count> producers;
      for (std::size_t p = 0; p < producers.size(); ++p) {
        producers[p] = std::jthread{[&, p] {
          for (auto i = p; i < hits.size(); i += producer_count) {
            work_item item{[&, i]() noexcept { ++hits[i]; }};
            for (;;) {
              auto result = pool.try_post(std::move(item));
              if (result)
                break;
              if (result.error() != submit_error::full || !item) {
                lost = true;
                return;
              }
              std::this_thread::yield();
            }
          }
        }};
      }
    }
    CHECK(pool.join());
    CHECK(resource.statistics().allocation_count == initial);
  }
  CHECK_FALSE(lost);
  for (auto& count : hits)
    CHECK(count == 1);
  CHECK(resource.statistics().bytes_in_use == 0);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("拒绝零 worker，构造分配失败后归还已申请的存储", "[pool.allocation]") {
  REQUIRE_THROWS_AS(thread_pool(thread_pool_options{.worker_count = 0}), std::invalid_argument);
  caors::tests::failing_resource resource;
  thread_pool_options config{
      .worker_count = 2, .queue_capacity = 2, .continuation_capacity = 1, .resource = resource};
  {
    thread_pool pool{config};
  }
  const auto allocations = resource.allocations;
  REQUIRE(allocations > 0);
  for (std::size_t i = 1; i <= allocations; ++i) {
    resource.allocations = 0;
    resource.fail_at = i;
    REQUIRE_THROWS_AS(thread_pool{config}, std::bad_alloc);
    CHECK(resource.bytes_in_use == 0);
  }
}
#endif
TEST_CASE("多个生产者并发扩充线程池的续体，每个许可可在关闭后兑现一次", "[p05]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 0}};
  std::array<std::array<continuation_permit, 40>, 4> reserved;
  std::atomic<unsigned> failures{};
  std::barrier start{4};
  {
    std::array<std::jthread, 4> producers;
    for (std::size_t i = 0; i < producers.size(); ++i) {
      producers[i] = std::jthread([&, i] {
        start.arrive_and_wait();
        for (auto& permit : reserved[i]) {
          auto result = pool.reserve_continuation();
          if (result)
            permit = std::move(*result);
          else
            ++failures;
        }
      });
    }
  }
  CHECK(failures.load() == 0);
  pool.close();
  std::atomic<unsigned> ran{};
  for (auto& group : reserved)
    for (auto& permit : group)
      CHECK(permit.try_post(work_item{[&ran]() noexcept { ++ran; }}));
  REQUIRE(pool.join());
  CHECK(ran.load() == 160);
}
TEST_CASE("池关闭等待非默认 Lane 的空闲驱动与已预留续体", "[pool.driver]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 0}};
  auto lane = pool.create_lane({0, 1, 1, 1});
  REQUIRE(lane);
  auto slot =
      (*lane)->reserve_driver(driver_callback{[]() noexcept { return driver_action::stop; }});
  REQUIRE(slot);
  auto permit = (*lane)->reserve_continuation();
  REQUIRE(permit);
  pool.close();
  CHECK(pool.state() == executor_state::draining);
  CHECK((*lane)->state() == executor_state::draining);
  std::atomic<int> calls{};
  REQUIRE(permit->try_post(work_item{[&]() noexcept { ++calls; }}));
  CHECK(pool.state() == executor_state::draining);
  slot->stop();
  REQUIRE(pool.join());
  CHECK(calls == 1);
  CHECK((*lane)->state() == executor_state::stopped);
}

} // namespace
