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
#include <semaphore>
#include <thread>

namespace {
using namespace caors;

TEST_CASE("运行中跨线程唤醒不会丢失，停止释放空闲许可", "[pool.driver]") {
  thread_pool host{{.worker_count = 2, .queue_capacity = 0}};
  std::binary_semaphore first{0}, second{0};
  std::latch allow{1};
  std::atomic<unsigned> calls{0}, active{0}, overlap{0};
  driver_callback callback{[&]() noexcept {
    if (++active != 1)
      ++overlap;
    const auto call = ++calls;
    if (call == 1) {
      first.release();
      allow.wait();
    } else if (call == 2) {
      second.release();
    }
    --active;
    return driver_action::idle;
  }};
  auto slot = host.reserve_driver(std::move(callback));
  REQUIRE(slot);
  REQUIRE(slot->request_schedule());
  const bool started = first.try_acquire_for(std::chrono::seconds{10});
  host.close();
  const bool scheduled = slot->request_schedule();
  const bool coalesced = slot->request_schedule();
  // 唤醒失败也必须先让首轮回调退出，否则停止驱动时可能一直等待。
  allow.count_down();
  const bool resumed = scheduled && second.try_acquire_for(std::chrono::seconds{10});
  slot->stop();
  REQUIRE(host.join());
  REQUIRE(started);
  CHECK(scheduled);
  CHECK(coalesced);
  CHECK(resumed);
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
  std::binary_semaphore started_a{0}, started_b{0};
  std::latch finish{1};
  std::atomic<int> completed{};
  auto block = [&](std::binary_semaphore& started) {
    return work_item{[&]() noexcept {
      started.release();
      finish.wait();
      ++completed;
    }};
  };
  REQUIRE(port.try_post(block(started_a)));
  const bool first_running = started_a.try_acquire_for(std::chrono::seconds{10});
  const auto posted = port.try_post(block(started_b));
  const bool second_running = posted && started_b.try_acquire_for(std::chrono::seconds{10});
  if (!first_running || !second_running) {
    finish.count_down();
    permit->reset();
    REQUIRE(pool.join());
    REQUIRE(first_running);
    REQUIRE(posted);
    REQUIRE(second_running);
  }
  const auto queued = port.try_post(work_item{[&]() noexcept { ++completed; }});
  work_item retry{[&]() noexcept { ++completed; }};
  auto full = port.try_post(std::move(retry));
  const bool retained = static_cast<bool>(retry);
  pool.close();
  auto closed = port.try_post(std::move(retry));
  const bool rejected = port.reserve_continuation().failed();
  const auto delivered = permit->try_post(std::move(retry));
  const auto state = pool.state();
  finish.count_down();
  permit->reset();
  REQUIRE(pool.join());
  CHECK(queued);
  CHECK((!full && full.error() == submit_error::full));
  CHECK(retained);
  CHECK((!closed && closed.error() == submit_error::closed));
  CHECK(rejected);
  CHECK(delivered);
  CHECK(state == executor_state::draining);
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
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
  while (pool.state() == executor_state::accepting && std::chrono::steady_clock::now() < deadline)
    std::this_thread::yield();
  const auto before_release = joined.load();
  const auto state = pool.state();
  permit->reset();
  first.join();
  second.join();
  CHECK(before_release == 0);
  CHECK(state == executor_state::draining);
  CHECK(joined == 2);
  CHECK(pool.join());
  CHECK(pool.state() == executor_state::stopped);
}

TEST_CASE("最后一个任务的捕获对象析构期间，池仍在排空", "[pool.destruction]") {
  thread_pool pool{{.worker_count = 1, .queue_capacity = 1}};
  std::binary_semaphore in_destructor{0};
  std::latch finish{1};
  int value{};
  auto deleter = [&](int*) noexcept {
    in_destructor.release();
    finish.wait();
  };
  std::unique_ptr<int, decltype(deleter)> payload{&value, deleter};
  // 投递被拒时捕获仍归调用者，先放行再销毁，避免测试线程等自己。
  work_item item{[owned = std::move(payload)]() noexcept { (void)owned; }};
  const auto posted = pool.try_post(std::move(item));
  if (!posted)
    finish.count_down();
  REQUIRE(posted);
  const bool destroying = in_destructor.try_acquire_for(std::chrono::seconds{10});
  pool.close();
  const auto state = pool.state();
  finish.count_down();
  REQUIRE(pool.join());
  REQUIRE(destroying);
  CHECK(state == executor_state::draining);
  CHECK(pool.state() == executor_state::stopped);
}

TEST_CASE("接纳普通任务后即使在移动捕获时关闭也不会丢失", "[pool.publication]") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 1}};
  struct gate {
    std::binary_semaphore moving{0};
    std::latch resume{1};
    bool armed{};
    int calls{};
  } shared;
  struct callback {
    gate& sync;
    explicit callback(gate& state) noexcept : sync(state) {}
    callback(callback&& other) noexcept : sync(other.sync) {
      if (std::exchange(sync.armed, false)) {
        sync.moving.release();
        sync.resume.wait();
      }
    }
    void operator()() noexcept { ++sync.calls; }
  };
  work_item item{callback{shared}};
  shared.armed = true;
  bool posted = false;
  std::jthread producer{[&] { posted = pool.try_post(std::move(item)).ok(); }};
  const bool moving = shared.moving.try_acquire_for(std::chrono::seconds{10});
  pool.close();
  const auto state = pool.state();
  shared.resume.count_down();
  producer.join();
  REQUIRE(pool.join());
  REQUIRE(moving);
  CHECK(state == executor_state::draining);
  CHECK(posted);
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
