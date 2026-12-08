// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/trace.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/integration/execution_diagnostics.h"

#include <array>
#include <atomic>
#include <semaphore>
#include <catch2/catch_all.hpp>
#include <stdexcept>
#include <utility>

namespace {
using namespace caors;
template <class F> struct receiver final : diagnostics::trace_sink {
  explicit receiver(F callback) : receive(std::move(callback)) {}
  void write(const diagnostics::trace_event& event) override { receive(event); }
  F receive;
};
} // namespace

TEST_CASE("串行工作、手动底层与游戏区间按实际嵌套计时", "[diagnostics][trace]") {
  execution::manual_executor main{2};
  execution::serial_executor serial{execution::executor_ref{main}, 1};
  std::array<diagnostics::trace_event, 3> events{};
  std::size_t count = 0;
  bool in_drain = true;
  receiver sink{[&](const diagnostics::trace_event& event) {
    // 回调期间查询状态也需要队列锁。
    in_drain &= main.state() == execution::executor_state::draining;
    if (count < events.size())
      events[count] = event;
    ++count;
  }};
  integration::execution_trace outer{sink, "main"}, inner{sink, "scene"};
  main.set_work_observer(&outer);
  serial.set_work_observer(&inner);
  auto permit = serial.reserve_continuation();
  REQUIRE(permit);
  serial.close();
  main.close();
  REQUIRE_FALSE(serial.try_post(execution::work_item{[]() noexcept {}}));
  REQUIRE(permit->try_post(
      execution::work_item{[&]() noexcept { diagnostics::scoped_zone zone{&sink, "load"}; }}));
  CHECK(count == 0);
  REQUIRE(main.poll() == 1);
  REQUIRE(count == 3);
  CHECK(in_drain);
  CHECK(events[0].name == "load");
  CHECK(events[1].name == "scene");
  CHECK(events[2].name == "main");
  for (const auto& event : events) {
    CHECK(event.thread == std::this_thread::get_id());
    CHECK(event.begin <= event.end);
  }
  for (std::size_t i = 1; i < events.size(); ++i) {
    CHECK(events[i].begin <= events[i - 1].begin);
    CHECK(events[i - 1].end <= events[i].end);
  }
  CHECK(serial.state() == execution::executor_state::stopped);
  main.set_work_observer(nullptr);
  serial.set_work_observer(nullptr);
}

TEST_CASE("关闭追踪和接收端递归均保留工作语义", "[diagnostics][trace]") {
  execution::manual_executor main{1};
  int calls = 0, events = 0;
  diagnostics::trace_sink* recursive = nullptr;
  receiver sink{[&](const diagnostics::trace_event&) {
    ++events;
    diagnostics::scoped_zone nested{recursive, "recursive"};
  }};
  recursive = &sink;
  integration::execution_trace observer{sink, "main"};
  auto run = [&] {
    REQUIRE(main.try_post(execution::work_item{[&]() noexcept { ++calls; }}));
    REQUIRE(main.poll() == 1);
  };
  {
    diagnostics::scoped_zone disabled{nullptr, "disabled"};
  }
  run();
  main.set_work_observer(&observer);
  run();
  run();
  main.set_work_observer(nullptr);
  run();
  CHECK(calls == 4);
  CHECK(events == 2);
  CHECK(sink.reentrant() == 2);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("离开异常作用域仍交付一次区间，接收端异常可以隔离", "[diagnostics][trace]") {
  unsigned visits = 0;
  receiver sink{[&](const diagnostics::trace_event&) {
    if (++visits == 1)
      throw std::runtime_error{"sink"};
  }};
  auto leave = [&] {
    diagnostics::scoped_zone zone{&sink, "unwind"};
    throw std::logic_error{"game"};
  };
  REQUIRE_THROWS_AS(leave(), std::logic_error);
  {
    diagnostics::scoped_zone zone{&sink, "retry"};
  }
  CHECK(visits == 2);
  CHECK(sink.failures() == 1);
}
#endif

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("线程池区间标记实际工作线程，join 后可以注销", "[diagnostics][trace]") {
  std::thread::id worker, producer;
  unsigned delivered = 0;
  receiver sink{[&](const diagnostics::trace_event& event) {
    ++delivered;
    producer = event.thread;
  }};
  integration::execution_trace observer{sink, "worker"};
  execution::thread_pool pool{{.worker_count = 1, .queue_capacity = 1}};
  pool.set_work_observer(&observer);
  REQUIRE(
      pool.try_post(execution::work_item{[&]() noexcept { worker = std::this_thread::get_id(); }}));
  REQUIRE(pool.join());
  pool.set_work_observer(nullptr);
  CHECK(delivered == 1);
  CHECK(worker != std::this_thread::get_id());
  CHECK(producer == worker);
}

TEST_CASE("两个工作线程可以同时向同一接收端交付区间", "[diagnostics][trace]") {
  std::array<std::thread::id, 2> threads{};
  std::atomic<unsigned> visits{0};
  std::binary_semaphore second_arrived{0};
  bool overlapped = false;
  receiver sink{[&](const diagnostics::trace_event& event) {
    const auto index = visits.fetch_add(1);
    if (index < threads.size())
      threads[index] = event.thread;
    if (index == 0)
      overlapped = second_arrived.try_acquire_for(std::chrono::seconds{3});
    else if (index == 1)
      second_arrived.release();
  }};
  integration::execution_trace observer{sink, "worker"};
  execution::thread_pool pool{{.worker_count = 2, .queue_capacity = 2}};
  pool.set_work_observer(&observer);
  REQUIRE(pool.try_post(execution::work_item{[]() noexcept {}}));
  REQUIRE(pool.try_post(execution::work_item{[]() noexcept {}}));
  REQUIRE(pool.join());
  CHECK(visits.load() == 2);
  CHECK(overlapped);
  CHECK(threads[0] != threads[1]);
  CHECK(sink.reentrant() == 0);
}
#endif
