// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

#include <array>
#include <atomic>
#include <latch>
#include <thread>

namespace {
using namespace caors::execution;

TEST_CASE("底层队列已满时可用同一任务重试，回调重入投递留到下一轮") {
  manual_executor main{1, 0};
  serial_executor serial{executor_ref{main}, 2, 1};
  const executor_ref port{serial};
  int trace = 0;
  bool nested = false;
  auto payload = std::make_unique<int>(1);
  work_item task{[&, data = std::move(payload)]() noexcept {
    trace = *data;
    nested = port.try_post(work_item{[&]() noexcept { trace = 12; }}).succeeded();
  }};
  REQUIRE(main.try_post(work_item{[]() noexcept {}}));
  REQUIRE(port.try_post(std::move(task)).error() == submit_error::full);
  REQUIRE(task);
  CHECK(main.poll() == 1);
  REQUIRE(port.try_post(std::move(task)));
  CHECK_FALSE(task);
  CHECK(trace == 0);
  CHECK(main.poll() == 1);
  CHECK(nested);
  CHECK(trace == 1);
  serial.close();
  CHECK(serial.state() == executor_state::draining);
  CHECK(main.poll() == 1);
  CHECK(trace == 12);
  CHECK(serial.state() == executor_state::stopped);
  REQUIRE(main.try_post(work_item{[]() noexcept {}}));
  CHECK(main.poll() == 1);
}

TEST_CASE("底层倒序开始调度时，串行执行器仍按发布顺序执行") {
  struct reverse_backend {
    std::array<work_item, 2> turns;
    std::size_t size{};
    caors::result<void, submit_error> try_post(work_item&& item) noexcept {
      if (size == turns.size())
        return caors::unexpected{submit_error::full};
      turns[size++] = std::move(item);
      return {};
    }
    caors::result<continuation_permit, submit_error> reserve_continuation() noexcept {
      return caors::unexpected{submit_error::full};
    }
  } backend;
  serial_executor serial{executor_ref{backend}, 2, 0};
  int trace = 0;
  REQUIRE(serial.try_post(work_item{[&]() noexcept { trace = 1; }}));
  REQUIRE(serial.try_post(work_item{[&]() noexcept { trace = trace * 10 + 2; }}));
  serial.close();
  backend.turns[1]();
  CHECK(trace == 0);
  CHECK(serial.state() == executor_state::draining);
  backend.turns[0]();
  CHECK(trace == 12);
  CHECK(serial.state() == executor_state::stopped);
}

TEST_CASE("多层串行许可贯穿底层关闭，失败和放弃均归还席位") {
  manual_executor main{1, 1};
  serial_executor outer{executor_ref{main}, 1, 1};
  serial_executor inner{executor_ref{outer}, 1, 1};
  const executor_ref port{inner};
  auto occupied = main.reserve_continuation();
  REQUIRE(occupied);
  CHECK(port.reserve_continuation().error() == submit_error::full);
  occupied->reset();
  auto unused = port.reserve_continuation();
  REQUIRE(unused);
  unused->reset();
  auto permit = port.reserve_continuation();
  REQUIRE(permit);
  CHECK(main.reserve_continuation().error() == submit_error::full);
  main.close();
  int calls = 0;
  work_item task{[&]() noexcept { ++calls; }};
  CHECK(port.try_post(std::move(task)).error() == submit_error::closed);
  REQUIRE(task);
  outer.close();
  inner.close();
  REQUIRE(permit->try_post(std::move(task)));
  CHECK(inner.state() == executor_state::draining);
  CHECK(main.poll() == 1);
  CHECK(calls == 1);
  CHECK(inner.state() == executor_state::stopped);
  CHECK(outer.state() == executor_state::stopped);
  CHECK(main.state() == executor_state::stopped);
}

TEST_CASE("串行回调执行期间其他 worker 可以处理不相关的工作") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 4}};
  serial_executor serial{executor_ref{pool}, 2, 0};
  std::latch running{1}, resume{1}, unrelated{1};
  std::atomic<bool> second{};
  REQUIRE(serial.try_post(work_item{[&]() noexcept {
    running.count_down();
    resume.wait();
  }}));
  running.wait();
  CHECK(serial.try_post(work_item{[&]() noexcept { second = true; }}));
  CHECK(pool.try_post(work_item{[&]() noexcept { unrelated.count_down(); }}));
  unrelated.wait();
  serial.close();
  CHECK_FALSE(second.load());
  CHECK(serial.state() == executor_state::draining);
  resume.count_down();
  CHECK(pool.join());
  CHECK(second.load());
  CHECK(serial.state() == executor_state::stopped);
}

TEST_CASE("串行任务析构捕获对象后才运行后继，本地队列满时不占用底层席位") {
  manual_executor main{3, 0};
  serial_executor serial{executor_ref{main}, 1, 0};
  int trace = 0;
  bool nested = false;
  auto destroy = [&](int*) noexcept {
    nested = serial.try_post(work_item{[&]() noexcept { trace = trace * 10 + 3; }}).succeeded();
    trace = trace * 10 + 2;
  };
  std::unique_ptr<int, decltype(destroy)> payload{&trace, destroy};
  REQUIRE(serial.try_post(work_item{[&, owned = std::move(payload)]() noexcept {
    (void)owned;
    trace = 1;
  }}));
  work_item retry{[&]() noexcept { trace = trace * 10 + 4; }};
  CHECK(serial.try_post(std::move(retry)).error() == submit_error::full);
  REQUIRE(retry);
  CHECK(main.poll() == 1);
  REQUIRE(nested);
  CHECK(trace == 12);
  CHECK(main.poll() == 1);
  REQUIRE(serial.try_post(std::move(retry)));
  CHECK(main.poll() == 1);
  CHECK(trace == 1234);
}

TEST_CASE("底层先执行再返回投递结果时，串行席位只发布一次且纳入排空") {
  struct delayed_return {
    manual_executor main{1, 0};
    std::latch posted{1}, resume{1};
    caors::result<void, submit_error> try_post(work_item&& item) noexcept {
      auto accepted = main.try_post(std::move(item));
      posted.count_down();
      resume.wait();
      return accepted;
    }
    auto reserve_continuation() noexcept { return main.reserve_continuation(); }
  } backend;
  serial_executor serial{executor_ref{backend}, 1, 0};
  bool accepted = false;
  int calls = 0;
  std::jthread producer{
      [&] { accepted = serial.try_post(work_item{[&]() noexcept { ++calls; }}).succeeded(); }};
  backend.posted.wait();
  serial.close();
  CHECK(backend.main.poll() == 1);
  CHECK(calls == 1);
  CHECK(serial.state() == executor_state::draining);
  backend.resume.count_down();
  producer.join();
  CHECK(accepted);
  CHECK(serial.state() == executor_state::stopped);
}

TEST_CASE("多个生产者共享线程池时，单个串行执行器按生产者顺序无重叠地完成") {
  caors::tracking_resource storage;
  thread_pool pool{{.worker_count = 4, .queue_capacity = 8}};
  {
    serial_executor serial{executor_ref{pool}, 4, 1, storage};
    const auto allocations = storage.statistics().allocation_count;
    std::array<std::atomic<int>, 4> sequence{};
    std::atomic<int> active{};
    std::atomic<bool> failed{};
    {
      std::array<std::jthread, 4> producers;
      for (std::size_t i = 0; i < producers.size(); ++i) {
        producers[i] = std::jthread{[&, i] {
          for (int n = 0; n < 40; ++n) {
            work_item item{[&, i, n]() noexcept {
              if (active.fetch_add(1) != 0 || sequence[i].fetch_add(1) != n)
                failed = true;
              std::this_thread::yield();
              --active;
            }};
            for (;;) {
              auto result = serial.try_post(std::move(item));
              if (result)
                break;
              if (!item || result.error() != submit_error::full) {
                failed = true;
                return;
              }
              std::this_thread::yield();
            }
          }
        }};
      }
    }
    serial.close();
    REQUIRE(pool.join());
    CHECK_FALSE(failed.load());
    for (auto& count : sequence)
      CHECK(count.load() == 40);
    CHECK(serial.state() == executor_state::stopped);
    CHECK(storage.statistics().allocation_count == allocations);
  }
  CHECK(storage.statistics().bytes_in_use == 0);
}
#if CAORS_HAS_EXCEPTIONS
TEST_CASE("串行续体扩容失败可重试，两层在关闭后兑现均无需再分配", "[p05]") {
  caors::tests::failing_resource storage;
  {
    manual_executor host{0, continuation_slots::growing(1), storage};
    serial_executor serial{executor_ref{host}, 0, continuation_slots::growing(1), storage};
    std::array<continuation_permit, 100> permits;
    auto first = serial.reserve_continuation();
    REQUIRE(first);
    permits[0] = std::move(*first);
    // 本地扩容失败，然后本地扩容成功但底层扩容失败。
    for (auto distance : {1, 2}) {
      storage.fail_at = storage.allocations + distance;
      auto failed = serial.reserve_continuation();
      REQUIRE_FALSE(failed);
      CHECK(failed.error() == submit_error::out_of_memory);
    }
    for (std::size_t i = 1; i < permits.size(); ++i) {
      auto permit = serial.reserve_continuation();
      REQUIRE(permit);
      permits[i] = std::move(*permit);
    }
    const auto allocations = storage.allocations;
    for (auto& permit : permits) {
      permit.reset();
      auto reused = serial.reserve_continuation();
      REQUIRE(reused);
      permit = std::move(*reused);
    }
    serial.close();
    host.close();
    unsigned ran{};
    for (auto& permit : permits)
      REQUIRE(permit.try_post(work_item{[&ran]() noexcept { ++ran; }}));
    CHECK(host.poll() == permits.size());
    CHECK(ran == permits.size());
    CHECK(storage.allocations == allocations);
    CHECK(serial.state() == executor_state::stopped);
    CHECK(host.state() == executor_state::stopped);
  }
  CHECK(storage.bytes_in_use == 0);
}
#endif
} // namespace
