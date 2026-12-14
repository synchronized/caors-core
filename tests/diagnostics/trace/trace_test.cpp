// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/runtime.h"
#include "caors/diagnostics/counter.h"
#include "caors/diagnostics/trace.h"
#include "caors/diagnostics/trace_buffer.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/integration/execution_diagnostics.h"
#include "caors/integration/memory_diagnostics.h"

#include <array>
#include <atomic>
#include <catch2/catch_all.hpp>
#include <semaphore>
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
  caors::manual_executor main{2};
  caors::serial_executor serial{caors::executor_ref{main}, 1};
  std::array<diagnostics::trace_event, 3> events{};
  std::size_t count = 0;
  bool in_drain = true;
  receiver sink{[&](const diagnostics::trace_event& event) {
    // 回调期间查询状态也需要队列锁。
    in_drain &= main.state() == caors::executor_state::draining;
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
  REQUIRE_FALSE(serial.try_post(caors::work_item{[]() noexcept {}}));
  REQUIRE(permit->try_post(
      caors::work_item{[&]() noexcept { diagnostics::scoped_zone zone{&sink, "load"}; }}));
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
  CHECK(serial.state() == caors::executor_state::stopped);
  main.set_work_observer(nullptr);
  serial.set_work_observer(nullptr);
}

TEST_CASE("关闭追踪和接收端递归均保留工作语义", "[diagnostics][trace]") {
  caors::manual_executor main{1};
  int calls = 0, events = 0;
  diagnostics::trace_sink* recursive = nullptr;
  receiver sink{[&](const diagnostics::trace_event&) {
    ++events;
    diagnostics::scoped_zone nested{recursive, "recursive"};
  }};
  recursive = &sink;
  integration::execution_trace observer{sink, "main"};
  auto run = [&] {
    REQUIRE(main.try_post(caors::work_item{[&]() noexcept { ++calls; }}));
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
  caors::thread_pool pool{{.worker_count = 1, .queue_capacity = 1}};
  pool.set_work_observer(&observer);
  REQUIRE(pool.try_post(caors::work_item{[&]() noexcept { worker = std::this_thread::get_id(); }}));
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
  caors::thread_pool pool{{.worker_count = 2, .queue_capacity = 2}};
  pool.set_work_observer(&observer);
  REQUIRE(pool.try_post(caors::work_item{[]() noexcept {}}));
  REQUIRE(pool.try_post(caors::work_item{[]() noexcept {}}));
  REQUIRE(pool.join());
  CHECK(visits.load() == 2);
  CHECK(overlapped);
  CHECK(threads[0] != threads[1]);
  CHECK(sink.reentrant() == 0);
}
#endif

TEST_CASE("逻辑区间可跨线程结束，捕获换代拒绝迟到记录", "[diagnostics][trace]") {
  using namespace caors::diagnostics;
  trace_buffer buffer{3};
  auto first = buffer.start();
  REQUIRE(first);
  CHECK_FALSE(buffer.start());
  const trace_context context{1, 2, 3, 4};
  std::string label = "request";
  auto token = buffer.begin_span(first, label, context);
  REQUIRE(token);
  label.clear();
  CHECK(buffer.instant(first, "sent", context));
  {
    scoped_zone slice{&buffer, "resume"};
  }
  CHECK_FALSE(buffer.instant(first, "full"));
  bool ended = false;
#if defined(__EMSCRIPTEN__)
  ended = buffer.end_span(token);
#else
  std::thread worker{[&] { ended = buffer.end_span(token); }};
  worker.join();
#endif
  REQUIRE(ended);
  CHECK_FALSE(buffer.end_span(token));
  REQUIRE(buffer.stop(first));
  std::array<captured_event, 3> output{};
  CHECK(buffer.snapshot(first, output) == 3);
  CHECK(output[0].name() == "request");
  CHECK(output[0].context.correlation == 4);
  CHECK(output[0].kind == trace_kind::span);
  CHECK_FALSE(output[0].incomplete);
#if !defined(__EMSCRIPTEN__)
  CHECK(output[0].first_thread != output[0].last_thread);
#endif
  CHECK(output[1].kind == trace_kind::instant);
  CHECK(output[1].begin == output[1].end);
  CHECK(output[2].kind == trace_kind::zone);
  CHECK(output[0].end >= output[2].end);
  auto second = buffer.start();
  REQUIRE(second != first);
  auto unfinished = buffer.begin_span(second, "other");
  REQUIRE(unfinished);
  CHECK_FALSE(buffer.end_span(token));
  CHECK_FALSE(buffer.stop(first));
  CHECK_FALSE(buffer.instant(first, "late"));
  CHECK_FALSE(buffer.instant(second, std::string(97, 'x')));
  CHECK(buffer.stop(second));
  CHECK_FALSE(buffer.end_span(unfinished));
  CHECK(buffer.snapshot(first, output) == 0);
  CHECK(buffer.snapshot(second, {}) == 1);
  CHECK(buffer.snapshot(second, output) == 1);
  CHECK(output[0].incomplete);
  CHECK(output[0].session == second);
  CHECK(output[0].name() == "other");
  CHECK(buffer.dropped() == 6);
}

TEST_CASE("跨捕获起点的同步区间标记不完整，较早结束的区间丢弃", "[diagnostics][trace]") {
  using namespace caors::diagnostics;
  trace_buffer buffer{2};
  auto session = buffer.start();
  auto before = std::chrono::steady_clock::time_point::min();
  buffer.record("previous", before, before);
  buffer.record("overlap", before, std::chrono::steady_clock::now());
  std::array<captured_event, 1> result{};
  REQUIRE(buffer.snapshot(session, result) == 1);
  CHECK(result[0].name() == "overlap");
  CHECK(result[0].incomplete);
  CHECK(buffer.dropped() == 1);
}

TEST_CASE("泄漏快照在分配归还后拥有文本，报告容量不足和截断", "[diagnostics][trace]") {
  using namespace caors::integration;
  std::array<allocation_snapshot, 1> records{};
  caors::debug_tracking_resource tracked;
  std::string label = "module";
  auto* p = tracked.allocate_debug(16, 16, label.c_str());
  auto missing = capture_leaks(tracked, {});
  CHECK(missing.total == 1);
  CHECK_FALSE(missing.complete());
  auto report = capture_leaks(tracked, records);
  tracked.deallocate(p, 16, 16);
  label.clear();
  CHECK(report.written == 1);
  CHECK(std::string_view{records[0].label.data()} == "module");
  CHECK(records[0].line != 0);
  CHECK(records[0].size == 16);
  label.assign(200, 'x');
  p = tracked.allocate_debug(8, 8, label.c_str());
  report = capture_leaks(tracked, records);
  tracked.deallocate(p, 8, 8);
  CHECK_FALSE(report.complete());
  CHECK(report.truncated == 1);
  CHECK(records[0].label.back() == 0);
  CHECK(capture_leaks(tracked, {}).complete());
}

namespace {
caors::task<bool> switch_for_trace(caors::executor_ref target) {
  co_return bool(co_await caors::schedule_on{target});
}
}
TEST_CASE("协程切换期间逻辑区间持续，两个执行切片不覆盖暂停点", "[diagnostics][trace]") {
  using namespace caors;
  using namespace caors::diagnostics;
  trace_buffer buffer{8};
  auto session = buffer.start();
  integration::execution_trace observer{buffer, "resume"};
  manual_executor first{4, 4}, second{4, 4};
  first.set_work_observer(&observer);
  second.set_work_observer(&observer);
  async_runtime runtime;
  auto span = buffer.begin_span(session, "task", {7, 8});
  auto task_handle =
      runtime.root_scope().spawn(switch_for_trace(executor_ref{second}), executor_ref{first});
  REQUIRE(task_handle);
  REQUIRE(first.poll() == 1);
  REQUIRE_FALSE(task_handle->ready());
  REQUIRE(buffer.instant(session, "suspended", {7, 8}));
  REQUIRE(second.poll() == 1);
  first.poll();
  REQUIRE(task_handle->ready());
  CHECK(std::move(*task_handle).get());
  REQUIRE(buffer.end_span(span));
  first.set_work_observer(nullptr);
  second.set_work_observer(nullptr);
  REQUIRE(buffer.stop(session));
  std::array<captured_event, 8> events{};
  REQUIRE(buffer.snapshot(session, events) >= 4);
  CHECK(events[0].kind == trace_kind::span);
  CHECK(events[1].kind == trace_kind::zone);
  CHECK(events[2].name() == "suspended");
  CHECK(events[3].kind == trace_kind::zone);
  CHECK(events[1].end <= events[2].begin);
  CHECK(events[2].end <= events[3].begin);
  CHECK(events[3].end <= events[0].end);
}

TEST_CASE("统计重置保留在用基线，当前读数和采样峰值独立", "[diagnostics][metrics]") {
  caors::tracking_resource resource;
  caors::gauge current;
  caors::peak maximum;
  auto sample = [&] {
    auto stats = resource.statistics();
    current.set(stats.bytes_in_use);
    maximum.observe(stats.peak_bytes_in_use);
  };
  auto* old = resource.allocate(16);
  auto* transient = resource.allocate(64);
  resource.deallocate(transient, 64);
  sample();
  resource.reset_statistics();
  const auto initial = resource.statistics();
  CHECK(initial.bytes_in_use == 16);
  CHECK(initial.peak_bytes_in_use == 16);
  CHECK(initial.bytes_allocated == 0);
  CHECK(initial.deallocation_count == 0);
  auto* next = resource.allocate(8);
  resource.deallocate(old, 16);
  sample();
  CHECK(current.snapshot() == 8);
  CHECK(maximum.snapshot() == 80);
  CHECK(resource.statistics().peak_bytes_in_use == 24);
  resource.deallocate(next, 8);
  CHECK(resource.statistics().bytes_in_use == 0);
}
