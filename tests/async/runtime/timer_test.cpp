// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/async/timer.h"
#include "caors/execution/manual_executor.h"
#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include "caors/execution/thread_pool.h"
#include <thread>
#endif

namespace {
using namespace caors;
using namespace std::chrono_literals;
using clock_type = timer_service::clock;

template <class F> bool pump_until(timer_service& timers, manual_executor& queue, F done) {
  const auto limit = clock_type::now() + 2s;
  while (!done() && clock_type::now() < limit) {
    timers.poll();
    queue.poll();
  }
  return done();
}

task<int> finish_after(scope& group, bool& stopped, bool& cleaned) {
  auto token = co_await this_coro::cancellation_token{};
  std::stop_callback note{token, [&]() noexcept { stopped = true; }};
  co_await group.join();
  cleaned = true;
  co_return 7;
}

TEST_CASE("定时睡眠在到期、取消和服务关闭后回到原执行器") {
  timer_service timers{1};
  manual_executor queue{1, 1};
  async_runtime rt{{.timers = &timers}};
  auto deadline = (clock_type::time_point::max)();
  SECTION("睡眠到期") {
    const auto start = clock_type::now();
    auto h = rt.root_scope().spawn(sleep_for(5ms), executor_ref{queue});
    REQUIRE(h);
    REQUIRE(pump_until(timers, queue, [&] { return h->ready(); }));
    std::move(*h).get();
    CHECK(clock_type::now() - start >= 5ms);
  }
  SECTION("已关闭的执行器仍能兑现取消") {
    auto h = rt.root_scope().spawn(sleep_until(deadline), executor_ref{queue});
    REQUIRE(h);
    REQUIRE(queue.poll() == 1);
    queue.close();
    REQUIRE(h->request_cancel());
    CHECK_FALSE(h->ready());
    REQUIRE(queue.poll() == 1);
    CHECK(h->cancelled());
  }
  SECTION("服务关闭唤醒等待者") {
    auto h = rt.root_scope().spawn(sleep_until(deadline), executor_ref{queue});
    REQUIRE(h);
    REQUIRE(queue.poll() == 1);
    timers.close();
    REQUIRE(queue.poll() == 1);
    CHECK(h->cancelled());
  }
  CHECK(rt.drained());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("超时先请求取消，直到子任务结束清理才报告结果") {
  timer_service timers{1};
  manual_executor queue{1, 2};
  async_runtime rt{{.timers = &timers}};
  auto group = rt.root_scope().make_child();
  auto gate = make_completion(group);
  REQUIRE(gate);
  bool stopped{}, cleaned{};
  auto run = [&](clock_type::duration delay) {
    return rt.root_scope().spawn(with_timeout(finish_after(group, stopped, cleaned), delay),
                                 executor_ref{queue});
  };
  SECTION("到期时仍有外部工作") {
    auto h = run(20ms);
    REQUIRE(h);
    REQUIRE(pump_until(timers, queue, [&] { return stopped; }));
    CHECK_FALSE(h->ready());
    CHECK_FALSE(cleaned);
    REQUIRE(gate->first.try_set_value());
    REQUIRE(pump_until(timers, queue, [&] { return h->ready(); }));
    CHECK(cleaned);
    CHECK_THROWS_AS(std::move(*h).get(), operation_timed_out);
  }
  SECTION("父任务取消与超时分别报告") {
    auto h = run(1h);
    REQUIRE(h);
    REQUIRE(queue.poll() == 1);
    REQUIRE(h->request_cancel());
    CHECK(stopped);
    queue.poll();
    CHECK_FALSE(h->ready());
    REQUIRE(gate->first.try_set_value());
    REQUIRE(pump_until(timers, queue, [&] { return h->ready(); }));
    CHECK(cleaned);
    CHECK(h->cancelled());
  }
  SECTION("工作先结束时保留原值") {
    auto h = run(1h);
    REQUIRE(h);
    REQUIRE(queue.poll() == 1);
    REQUIRE(gate->first.try_set_value());
    REQUIRE(pump_until(timers, queue, [&] { return h->ready(); }));
    CHECK_FALSE(stopped);
    CHECK(std::move(*h).get() == 7);
  }
  CHECK(rt.drained());
}

TEST_CASE("定时操作报告配置错误、容量不足和子任务异常") {
  timer_service timers{1};
  manual_executor queue{1, 1};
  async_runtime rt{{.timers = &timers}}, bare;
  auto target = executor_ref{queue};
  auto missing = bare.root_scope().spawn(sleep_for(1h), target);
  REQUIRE(missing);
  queue.poll();
  CHECK_THROWS_AS(std::move(*missing).get(), std::logic_error);
  auto zero = bare.root_scope().spawn(sleep_for(0ms), target);
  REQUIRE(zero);
  queue.poll();
  std::move(*zero).get();
  auto busy = rt.root_scope().spawn(with_timeout(sleep_for(1h), 2h), target);
  REQUIRE(busy);
  REQUIRE(pump_until(timers, queue, [&] { return busy->ready(); }));
  CHECK_THROWS_AS(std::move(*busy).get(), std::runtime_error);
  auto skipped = rt.root_scope().spawn(with_timeout(sleep_for(1h), 0ms), target);
  REQUIRE(skipped);
  queue.poll();
  CHECK_THROWS_AS(std::move(*skipped).get(), operation_timed_out);
  CHECK(rt.drained());
}
#endif

#if CAORS_HAS_BACKGROUND_THREADS && CAORS_HAS_EXCEPTIONS
task<std::unique_ptr<int>> switched_value(executor_ref target) {
  if (!(co_await schedule_on{target}))
    throw std::runtime_error{"executor rejected transfer"};
  co_return std::make_unique<int>(42);
}

TEST_CASE("限时子任务跨 worker 返回只移动结果，清理与父任务取消可并发") {
  timer_service timers{2};
  thread_pool pool{{.worker_count = 2, .queue_capacity = 2, .continuation_capacity = 4}};
  async_runtime rt{{.timers = &timers}};
  auto target = executor_ref{pool};
  for (int i = 0; i < 32; ++i) {
    auto h = rt.root_scope().spawn(with_timeout(switched_value(target), 1h), target);
    REQUIRE(h);
    if (i % 2) {
      std::this_thread::yield();
      h->request_cancel();
    }
    while (!rt.drained())
      std::this_thread::yield();
    CAPTURE(i);
    REQUIRE(h->ready());
    if (h->cancelled()) {
      // 只有主动取消的轮次允许取消抢先完成。
      CHECK(i % 2 == 1);
      CHECK_THROWS_AS(std::move(*h).get(), operation_cancelled);
    } else {
      auto value = std::move(*h).get();
      REQUIRE(value);
      CHECK(*value == 42);
    }
  }
  REQUIRE(pool.join());
}
#endif
} // namespace

namespace {
TEST_CASE("非抛出超时保留业务结果并等待子任务实际清理", "[async][timed]") {
  timer_service timers{1};
  manual_executor executor{2, 2};
  async_runtime runtime{{.timers = &timers}};
  auto group = runtime.root_scope().make_child();
  auto gate = make_completion(group).value();
  bool stopped{}, cleaned{};
  auto target = executor_ref{executor};
  auto h = runtime.root_scope()
               .spawn(try_with_timeout(finish_after(group, stopped, cleaned), 10ms), target)
               .value();
  REQUIRE(executor.poll() == 1);
  REQUIRE(pump_until(timers, executor, [&] { return stopped; }));
  CHECK_FALSE(h.ready());
  CHECK_FALSE(cleaned);
  REQUIRE(gate.first.try_set_value());
  REQUIRE(pump_until(timers, executor, [&] { return h.ready(); }));
  CHECK(cleaned);
  auto outcome = std::move(h).get();
  REQUIRE_FALSE(outcome);
  CHECK(outcome.error().code == operation_errc::timed_out);
  CHECK(runtime.drained());
}

TEST_CASE("定时任务接纳失败与等待期间取消分开报告", "[async][timed]") {
  timer_service timers{1};
  manual_executor executor{3, 2};
  async_runtime runtime{{.timers = &timers}}, bare;
  auto target = executor_ref{executor};
  auto missing = bare.root_scope().spawn(try_sleep_for(1h), target).value();
  auto held = runtime.root_scope().spawn(try_sleep_for(1h), target).value();
  auto rejected = runtime.root_scope().spawn(try_sleep_for(1h), target).value();
  REQUIRE(executor.poll() == 3);
  CHECK(std::move(missing).get().error().submission == submit_error::invalid);
  auto failure = std::move(rejected).get();
  REQUIRE_FALSE(failure);
  CHECK(failure.error().code == operation_errc::timer_rejected);
  CHECK(failure.error().submission == submit_error::full);
  REQUIRE(held.request_cancel());
  REQUIRE(pump_until(timers, executor, [&] { return held.ready(); }));
  CHECK(std::move(held).get().error().code == operation_errc::cancelled);
  auto zero = runtime.root_scope().spawn(try_sleep_for(0ms), target).value();
  REQUIRE(executor.poll() == 1);
  CHECK(std::move(zero).get());
}
} // namespace

namespace {
task<void> finish_void() { co_return; }

TEST_CASE("限时等待处理 void 成功和子任务已确认取消", "[async][timed]") {
  timer_service timers{1};
  manual_executor executor{1, 2};
  async_runtime runtime{{.timers = &timers}};
  auto& root = runtime.root_scope();
  auto target = executor_ref{executor};
  auto success = root.spawn(try_with_timeout(finish_void(), 1h), target).value();
  REQUIRE(pump_until(timers, executor, [&] { return success.ready(); }));
  CHECK(std::move(success).get());
#if CAORS_HAS_EXCEPTIONS
  auto source = make_completion(runtime).value();
  REQUIRE(source.first.try_set_cancelled());
  auto wait = [](shared_operation<void> input) -> task<void> { co_await input; };
  auto cancelled = root.spawn(try_with_timeout(wait(source.second), 1h), target).value();
  REQUIRE(pump_until(timers, executor, [&] { return cancelled.ready(); }));
  auto outcome = std::move(cancelled).get();
  REQUIRE_FALSE(outcome);
  CHECK(outcome.error().code == operation_errc::cancelled);
#endif
  CHECK(runtime.drained());
}
} // namespace
