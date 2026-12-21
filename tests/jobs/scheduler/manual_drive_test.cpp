// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/scheduler.h"
#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include <chrono>
#include <latch>
#include <semaphore>
#include <thread>
#endif

namespace {
using namespace caors::jobs;
using namespace caors;

TEST_CASE("Inline 只在调用线程执行指定图，终态后可以重用", "[jobs.inline]") {
  auto empty = job_graph_builder{}.build();
  REQUIRE(empty);
  REQUIRE(execute_inline(*empty).value() == job_status::succeeded);

  scheduler manual{manual_drive};
  job_graph_builder other_builder;
  int other_calls{};
  other_builder.add([&](job_context&) noexcept { ++other_calls; });
  auto other = std::move(other_builder).build();
  REQUIRE(other);
  auto pending = manual.submit(*other);
  REQUIRE(pending);
  CHECK(execute_inline(*other).error() == job_error::busy);

  static thread_local int thread_marker;
  const int* caller = &thread_marker;
  int value{};
  bool same_thread{}, forbidden{};
  job_graph_builder builder;
  auto first = builder.add([&](job_context&) noexcept {
    same_thread = (&thread_marker == caller);
    auto nested = execute_inline(*empty);
    forbidden = !nested && nested.error() == job_error::forbidden;
    ++value;
  });
  auto second = builder.add([&](job_context&) noexcept { value *= 2; });
  REQUIRE(builder.precede(first, second));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  REQUIRE(execute_inline(*graph).value() == job_status::succeeded);
  CHECK(value == 2);
  REQUIRE(execute_inline(*graph).value() == job_status::succeeded);
  CHECK(value == 6);
  CHECK(same_thread);
  CHECK(forbidden);
  CHECK(other_calls == 0);
  CHECK(pending->status() == job_status::pending);
  CHECK(manual.pump(1) == 1);
}

TEST_CASE("Inline 返回失败终态，跳过依赖失败节点的后继", "[jobs.inline]") {
  job_graph_builder builder;
  int skipped{}, independent{};
  auto fail = builder.add([](job_context& ctx) noexcept { ctx.fail(); });
  auto child = builder.add([&](job_context&) noexcept { ++skipped; });
  builder.add([&](job_context&) noexcept { ++independent; });
  REQUIRE(builder.precede(fail, child));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  REQUIRE(execute_inline(*graph).value() == job_status::failed);
  CHECK(skipped == 0);
  CHECK(independent == 1);
}

TEST_CASE("失败策略只取消当前运行树，默认继续独立节点", "[jobs.policy]") {
  scheduler jobs{manual_drive};
  int calls{};
  job_graph_builder builder;
  for (int i = 0; i < 4; ++i)
    builder.add([&](job_context& ctx) noexcept {
      if (++calls == 1)
        ctx.fail();
    });
  auto graph = std::move(builder).build().value();
  CHECK(execute_inline(graph).value() == job_status::failed);
  CHECK(calls == 4);
  calls = 0;
  job_run_options options{.failure_policy = job_failure_policy::cancel_remaining};
  CHECK(execute_inline(graph, options).value() == job_status::failed);
  CHECK(calls == 1);
  calls = 0;
  bool other{};
  job_graph_builder another;
  another.add([&](job_context&) noexcept { other = true; });
  auto first = jobs.submit(graph, options);
  REQUIRE(first);
  auto second = jobs.submit(std::move(another).build().value());
  REQUIRE(second);
  CHECK(jobs.pump(10) == 2);
  CHECK(calls == 1);
  CHECK(other);
  CHECK(first->status() == job_status::failed);
  CHECK(second->status() == job_status::succeeded);
  options.failure_policy = static_cast<job_failure_policy>(99);
  CHECK(jobs.submit(graph, options).error() == job_error::invalid);
}

TEST_CASE("子图失败传播到根图并取消未领取的同级工作", "[jobs.policy]") {
  scheduler jobs{manual_drive};
  int calls{};
  job_graph_builder child;
  for (int i = 0; i < 4; ++i)
    child.add([&](job_context& ctx) noexcept {
      if (++calls == 1)
        ctx.fail();
    });
  auto nested = std::move(child).build().value();
  bool accepted{};
  job_graph_builder builder;
  builder.add([&](job_context& ctx) noexcept { accepted = ctx.spawn_joined(nested).has_value(); });
  auto graph = std::move(builder).build().value();
  auto job = jobs.submit(
      graph, {.subgraphs = {4, 4, 1}, .failure_policy = job_failure_policy::cancel_remaining});
  REQUIRE(job);
  CHECK(jobs.pump(10) == 2);
  CHECK(accepted);
  CHECK(calls == 1);
  CHECK(job->status() == job_status::failed);
  CHECK(jobs.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("失败取消等待在途节点，外部取消不覆盖失败", "[jobs.policy]") {
  scheduler jobs{manual_drive};
  std::binary_semaphore entered{0};
  std::latch release{1};
  std::atomic<int> calls{};
  bool stopped{};
  job_graph_builder builder;
  for (int i = 0; i < 3; ++i) {
    builder.add([&](job_context& ctx) noexcept {
      if (++calls == 1) {
        entered.release();
        release.wait();
        stopped = ctx.stop_requested();
      } else {
        ctx.fail();
      }
    });
  }
  auto graph = std::move(builder).build().value();
  auto run = jobs.submit(graph, {.failure_policy = job_failure_policy::cancel_remaining});
  REQUIRE(run);
  std::size_t executed{};
  std::jthread worker([&] { executed = jobs.pump(1); });
  if (!entered.try_acquire_for(std::chrono::seconds{10})) {
    release.count_down();
    worker.join();
    FAIL("节点启动超时");
  }
  const auto pumped = jobs.pump(2);
  const bool ready = run->ready();
  const bool accepted = run->request_cancel();
  release.count_down();
  worker.join();
  CHECK(executed == 1);
  CHECK(pumped == 1);
  CHECK_FALSE(ready);
  CHECK_FALSE(accepted);
  CHECK(stopped);
  CHECK(calls == 2);
  CHECK(run->status() == job_status::failed);
}
#endif

TEST_CASE("定向推进校验归属，按实际运行节点数扣除预算", "[jobs.targeted]") {
  scheduler jobs{manual_drive}, foreign{manual_drive};
  int other_calls{}, skipped{};
  job_graph_builder other_builder;
  other_builder.add([&](job_context&) noexcept { ++other_calls; });
  auto other_graph = std::move(other_builder).build();
  REQUIRE(other_graph);
  auto other = jobs.submit(*other_graph);
  REQUIRE(other);

  bool nested_forbidden{};
  job_graph_builder builder;
  auto first = builder.add([&](job_context& ctx) noexcept {
    auto nested = jobs.pump(*other, 1);
    nested_forbidden = !nested && nested.error() == job_error::forbidden;
    ctx.fail();
  });
  auto child = builder.add([&](job_context&) noexcept { ++skipped; });
  builder.add([](job_context&) noexcept {});
  REQUIRE(builder.precede(first, child));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  jobs.close();
  auto target = std::move(*run);
  CHECK(jobs.pump(*run, 1).error() == job_error::invalid);
  CHECK(foreign.pump(target, 0).error() == job_error::invalid);
  // 非零预算也必须先拒绝外部句柄，不能领取节点。
  CHECK(foreign.pump(target, 1).error() == job_error::invalid);
  CHECK_FALSE(nested_forbidden);
  CHECK(other_calls == 0);
  CHECK(jobs.pump(target, 0).value() == 0);
  CHECK(target.status() == job_status::pending);
  CHECK(jobs.pump(target, 1).value() == 1);
  CHECK_FALSE(target.ready());
  CHECK(jobs.pump(target, 8).value() == 1);
  CHECK(nested_forbidden);
  CHECK(target.status() == job_status::failed);
  CHECK(jobs.pump(target, 1).value() == 0);
  CHECK(skipped == 0);
  CHECK(other_calls == 0);
  CHECK(other->status() == job_status::pending);
  CHECK(jobs.pump(1) == 1);
  CHECK(other_calls == 1);
}

TEST_CASE("定向推进固定入口句柄，自动轮次独立排空", "[jobs.targeted]") {
  manual_executor queue{0, 2};
  scheduler jobs{executor_ref{queue}};
  int calls{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++calls; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  const auto original = *run;
  original.on_complete(
      caors::unique_function<void(job_status) noexcept>{[&](job_status) noexcept {
        auto again = jobs.submit(*graph);
        if (again)
          *run = std::move(*again);
      }});
  CHECK(jobs.pump(*run, 8).value() == 1);
  CHECK(original.ready());
  CHECK(run->status() == job_status::pending);
  CHECK(jobs.pump(original, 1).value() == 0);
  CHECK(calls == 1);
  CHECK_FALSE(jobs.drained());
  queue.poll();
  CHECK(calls == 2);
  CHECK(run->ready());
  CHECK(jobs.drained());
}

TEST_CASE("手动推进按节点计费，关闭后两张图仍按预算完成", "[jobs.manual]") {
  scheduler jobs{manual_drive};
  int left{}, right{};
  auto chain = [](int& value) {
    job_graph_builder builder;
    auto a = builder.add([&](job_context&) noexcept { value = 3; });
    auto b = builder.add([&](job_context&) noexcept { value *= 7; });
    REQUIRE(builder.precede(a, b));
    return std::move(builder).build();
  };
  auto a = chain(left), b = chain(right);
  REQUIRE(a);
  REQUIRE(b);
  auto first = jobs.submit(*a), second = jobs.submit(*b);
  REQUIRE(first);
  REQUIRE(second);
  CHECK(first->status() == job_status::pending);
  jobs.close();
  CHECK(jobs.submit(*a).error() == job_error::closed);
  CHECK(jobs.pump(0) == 0);
  CHECK(left + right == 0);
  CHECK_FALSE(jobs.drained());
  CHECK(jobs.pump(1) == 1);
  CHECK(left + right == 3);
  CHECK(jobs.pump(1) == 1);
  CHECK(left == 3);
  CHECK(right == 3);
  CHECK(jobs.pump(99) == 2);
  CHECK(left == 21);
  CHECK(right == 21);
  CHECK(first->status() == job_status::succeeded);
  CHECK(second->status() == job_status::succeeded);
  CHECK(jobs.drained());
}

TEST_CASE("手动与自动调度共享图执行权，只在自动提交时预留席位", "[jobs.manual]") {
  manual_executor queue{0, 1};
  scheduler automatic{executor_ref{queue}}, manual{manual_drive};
  int calls{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++calls; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  const auto copy = *graph;
  auto held = queue.reserve_continuation();
  REQUIRE(held);
  CHECK(automatic.submit(copy).error() == job_error::full);
  auto first = manual.submit(*graph);
  REQUIRE(first);
  CHECK(automatic.submit(copy).error() == job_error::busy);
  CHECK(queue.poll() == 0);
  CHECK(first->request_cancel());
  CHECK(first->status() == job_status::cancelled);
  CHECK_FALSE(first->request_cancel());
  CHECK(manual.drained());
  CHECK(calls == 0);
  held->reset();
  auto second = automatic.submit(copy);
  REQUIRE(second);
  CHECK(manual.submit(*graph).error() == job_error::busy);
  CHECK(queue.poll() == 1);
  CHECK(second->status() == job_status::succeeded);
  auto third = manual.submit(*graph);
  REQUIRE(third);
  CHECK(manual.pump(1) == 1);
  CHECK(calls == 2);
}

TEST_CASE("手动模式空图立即完成，失败分支只计实际运行的节点", "[jobs.manual]") {
  scheduler jobs{manual_drive};
  auto empty = job_graph_builder{}.build();
  REQUIRE(empty);
  auto instant = jobs.submit(*empty);
  REQUIRE(instant);
  CHECK(instant->status() == job_status::succeeded);
  CHECK(jobs.drained());

  job_graph_builder builder;
  int blocked{}, independent{}, notifications{};
  std::size_t nested{};
  auto fail = builder.add([&](job_context& ctx) noexcept {
    nested = jobs.pump(1);
    ctx.fail();
  });
  auto child = builder.add([&](job_context&) noexcept { ++blocked; });
  builder.add([&](job_context&) noexcept { ++independent; });
  REQUIRE(builder.precede(fail, child));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  bool draining_at_delivery{};
  run->on_complete(
      caors::unique_function<void(job_status) noexcept>{[&](job_status status) noexcept {
        draining_at_delivery = run->ready() && !jobs.drained();
        if (status == job_status::failed)
          ++notifications;
      }});
  CHECK(jobs.pump(3) == 2);
  CHECK(nested == 0);
  CHECK(blocked == 0);
  CHECK(independent == 1);
  CHECK(run->status() == job_status::failed);
  CHECK(draining_at_delivery);
  CHECK(notifications == 1);
  CHECK(jobs.drained());
}

task<void> wait_for_jobs(scope& owner) { co_await owner.join(); }

TEST_CASE("作用域先接纳再提交，拒绝时回收活动且保留参数", "[jobs.scoped]") {
  async_runtime runtime{{.max_active_operations = 1}};
  auto owner = runtime.root_scope().make_child();
  scheduler jobs{manual_drive};
  int calls{};
  job_graph_builder_for<int> builder;
  builder.add([&](job_context&, const int& value) noexcept { calls += value; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto binding = run_binding<int>::own(7);
  auto submit = [&] { return integration::submit_job(owner, jobs, *graph, std::move(binding)); };
  SECTION("父级已满") {
    auto held = make_completion<void>(runtime);
    REQUIRE(held);
    auto result = submit();
    REQUIRE_FALSE(result);
    CHECK(std::get<submit_error>(result.error()) == submit_error::full);
  }
  SECTION("作用域已关闭") {
    owner.close();
    auto result = submit();
    REQUIRE_FALSE(result);
    CHECK(std::get<submit_error>(result.error()) == submit_error::closed);
  }
  SECTION("调度器已关闭") {
    jobs.close();
    auto result = submit();
    REQUIRE_FALSE(result);
    CHECK(std::get<job_error>(result.error()) == job_error::closed);
  }
  SECTION("图忙") {
    auto prior = jobs.submit(*graph, run_binding<int>::own(1));
    REQUIRE(prior);
    auto result = submit();
    REQUIRE_FALSE(result);
    CHECK(std::get<job_error>(result.error()) == job_error::busy);
    CHECK(prior->request_cancel());
  }
  CHECK(binding);
  CHECK(owner.empty());
  CHECK(runtime.drained());
  CHECK(jobs.pump(1) == 0);
  CHECK(calls == 0);
}

TEST_CASE("作用域汇合等待参数、回调及捕获释放", "[jobs.scoped]") {
  async_runtime runtime;
  auto owner = runtime.root_scope().make_child();
  scheduler jobs{manual_drive};
  manual_executor host{1, 1};
  using value = std::shared_ptr<int>;
  job_graph_builder_for<value> builder;
  builder.add([](job_context&, const value&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto payload = std::make_shared<int>(1);
  std::weak_ptr<int> bound = payload;
  auto job =
      integration::submit_job(owner, jobs, *graph, run_binding<value>::own(std::move(payload)));
  REQUIRE(job);
  auto capture = std::make_shared<int>(2);
  std::weak_ptr<int> captured = capture;
  bool callback{};
  job->run.on_complete(unique_function<void(job_status) noexcept>{
      [&, keep = std::move(capture)](job_status) noexcept {
        callback = bound.expired() && *keep == 2 && !owner.empty() && !job->retired.ready();
      }});
  owner.close();
  auto joined = runtime.root_scope().spawn(wait_for_jobs(owner), executor_ref{host});
  REQUIRE(joined);
  REQUIRE(host.poll() == 1);
  CHECK_FALSE(joined->ready());
  CHECK(jobs.pump(1) == 1);
  CHECK(callback);
  CHECK(captured.expired());
  REQUIRE(job->retired.ready());
  CHECK(**job->retired.try_get() == job_status::succeeded);
  CHECK(owner.empty());
  CHECK(host.poll() == 1);
  CHECK(joined->ready());
  CHECK(runtime.drained());
}

TEST_CASE("作用域取消覆盖发布前与排队阶段，空图立即归还活动", "[jobs.scoped]") {
  async_runtime runtime;
  auto owner = runtime.root_scope().make_child();
  manual_executor host{2, 2};
  scheduler jobs{executor_ref{host}};
  int calls{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++calls; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  SECTION("立即完成") {
    auto empty = job_graph_builder{}.build();
    REQUIRE(empty);
    auto job = integration::submit_job(owner, jobs, *empty);
    REQUIRE(job);
    CHECK(job->retired.ready());
    CHECK(job->run.status() == job_status::succeeded);
  }
  SECTION("父作用域先取消") {
    runtime.root_scope().request_cancel();
    auto job = integration::submit_job(owner, jobs, *graph);
    REQUIRE(job);
    CHECK(job->run.status() == job_status::cancelled);
  }
  SECTION("丢弃句柄仍跟踪，旧投递由调度器排空") {
    {
      auto job = integration::submit_job(owner, jobs, *graph);
      REQUIRE(job);
    }
    CHECK_FALSE(owner.empty());
    owner.request_cancel();
    CHECK(owner.empty());
    CHECK_FALSE(jobs.drained());
  }
  CHECK(runtime.drained());
  jobs.close();
  host.poll();
  CHECK(jobs.drained());
  CHECK(calls == 0);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("作用域取消必须等已开始的节点退出", "[jobs.scoped]") {
  async_runtime runtime;
  auto owner = runtime.root_scope().make_child();
  scheduler jobs{manual_drive};
  std::binary_semaphore entered{0};
  std::latch release{1};
  bool cancelled{};
  job_graph_builder builder;
  builder.add([&](job_context& ctx) noexcept {
    entered.release();
    release.wait();
    cancelled = ctx.stop_requested();
  });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto job = integration::submit_job(owner, jobs, *graph);
  REQUIRE(job);
  std::size_t executed{};
  std::jthread worker([&] { executed = jobs.pump(1); });
  if (!entered.try_acquire_for(std::chrono::seconds{10})) {
    release.count_down();
    worker.join();
    FAIL("节点启动超时");
  }
  owner.request_cancel();
  const bool empty_before_exit = owner.empty();
  const bool retired_before_exit = job->retired.ready();
  const bool ready_before_exit = job->run.ready();
  release.count_down();
  worker.join();
  CHECK_FALSE(empty_before_exit);
  CHECK_FALSE(retired_before_exit);
  CHECK_FALSE(ready_before_exit);
  CHECK(executed == 1);
  CHECK(cancelled);
  CHECK(job->run.status() == job_status::cancelled);
  REQUIRE(job->retired.ready());
  const auto retired = job->retired.try_get();
  REQUIRE(retired);
  CHECK(**retired == job_status::cancelled);
  CHECK(owner.empty());
  CHECK(jobs.drained());
  CHECK(runtime.drained());
}
#endif

TEST_CASE("观察作业的接纳与撤回不取消已提交的图", "[jobs.manual]") {
  scheduler jobs{manual_drive};
  manual_executor host{1, 1};
  job_graph_builder builder;
  builder.add([](job_context&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  SECTION("根作用域容量不足") {
    caors::async_runtime runtime{{.max_active_operations = 1}};
    auto observer =
        runtime.root_scope().spawn(caors::integration::try_await_job(*run), executor_ref{host});
    REQUIRE(observer);
    REQUIRE(host.poll() == 1);
    auto result = std::move(*observer).get();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == caors::operation_errc::admission_rejected);
    CHECK(result.error().submission == caors::submit_error::full);
    CHECK(runtime.drained());
    CHECK_FALSE(run->ready());
    CHECK(jobs.pump(1) == 1);
  }
  SECTION("撤回后外部操作跟踪到图终态") {
    caors::async_runtime runtime;
    auto observer =
        runtime.root_scope().spawn(caors::integration::try_await_job(*run), executor_ref{host});
    REQUIRE(observer);
    REQUIRE(host.poll() == 1);
    REQUIRE(observer->request_cancel());
    REQUIRE(host.poll() == 1);
    auto result = std::move(*observer).get();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == caors::operation_errc::cancelled);
    CHECK_FALSE(runtime.drained());
    CHECK_FALSE(run->ready());
    CHECK(jobs.pump(1) == 1);
    CHECK(runtime.drained());
  }
  CHECK(run->status() == job_status::succeeded);
}

TEST_CASE("手动图完成后等待协程回到自己的执行器", "[jobs.manual]") {
  scheduler jobs{manual_drive};
  manual_executor host{1, 1};
  caors::async_runtime runtime;
  job_graph_builder builder;
  builder.add([](job_context&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  auto joined = runtime.root_scope().spawn(caors::integration::await_job(*run), executor_ref{host});
  REQUIRE(joined);
  host.poll();
  CHECK_FALSE(run->ready());
  host.close();
  runtime.close();
  jobs.close();
#if CAORS_HAS_BACKGROUND_THREADS
  REQUIRE(jobs.help_until(*run));
#else
  CHECK(jobs.help_until(*run).error() == job_error::forbidden);
  CHECK(run->wait().error() == job_error::forbidden);
  CHECK(jobs.pump(1) == 1);
#endif
  CHECK(jobs.drained());
  CHECK_FALSE(joined->ready());
  host.poll();
  CHECK(std::move(*joined).get() == job_status::succeeded);
  CHECK(runtime.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("手动节点执行期间关闭并取消，实际退出后才排空", "[jobs.manual]") {
  scheduler jobs{manual_drive};
  std::binary_semaphore entered{0};
  std::latch release{1};
  bool saw_cancel{}, child_ran{};
  job_graph_builder builder;
  auto parent = builder.add([&](job_context& ctx) noexcept {
    entered.release();
    release.wait();
    saw_cancel = ctx.stop_requested();
    ctx.fail();
  });
  auto child = builder.add([&](job_context&) noexcept { child_ran = true; });
  REQUIRE(builder.precede(parent, child));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  std::size_t executed{};
  std::jthread host{[&] { executed = jobs.pump(2); }};
  if (!entered.try_acquire_for(std::chrono::seconds{10})) {
    release.count_down();
    host.join();
    FAIL("节点启动超时");
  }
  const auto targeted = jobs.pump(*run, 2);
  jobs.close();
  const bool accepted = run->request_cancel();
  const bool ready = run->ready();
  const bool drained = jobs.drained();
  const auto pumped = jobs.pump(1);
  release.count_down();
  host.join();
  REQUIRE(targeted);
  CHECK(*targeted == 0);
  CHECK(accepted);
  CHECK_FALSE(ready);
  CHECK_FALSE(drained);
  CHECK(pumped == 0);
  CHECK(executed == 1);
  CHECK(saw_cancel);
  CHECK_FALSE(child_ran);
  CHECK(run->status() == job_status::failed);
  CHECK(jobs.drained());
}
#endif
} // namespace
