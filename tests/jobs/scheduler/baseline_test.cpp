// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/scheduler.h"

#include <catch2/catch_all.hpp>
#include <memory>
#include <optional>
#include <utility>
#if CAORS_HAS_BACKGROUND_THREADS
#include <array>
#include <atomic>
#include <barrier>
#include <latch>
#include <thread>
#endif

namespace {
using namespace caors;
using namespace caors::jobs;
using completion = caors::unique_function<void(job_status) noexcept>;

// 许可由真实队列发放；在成功取得许可与返回给 Scheduler 之间插入可控动作。
struct observed_executor {
  manual_executor& queue;
  work_item after_reserve;
  auto try_post(work_item&& item) noexcept { return queue.try_post(std::move(item)); }
  auto reserve_continuation() noexcept {
    auto permit = queue.reserve_continuation();
    if (permit)
      after_reserve();
    return permit;
  }
};

TEST_CASE("空图无需队列席位，空回调在构图时拒绝", "[jobs.baseline]") {
  job_graph_builder invalid;
  invalid.add(job_function{});
  REQUIRE(std::move(invalid).build().error() == job_error::invalid);

  manual_executor queue{0, 0};
  scheduler jobs{executor_ref{queue}};
  auto graph = job_graph_builder{}.build();
  REQUIRE(graph);
  int completed{};
  for (int i = 0; i < 2; ++i) {
    auto run = jobs.submit(*graph);
    REQUIRE(run);
    CHECK(run->ready());
    CHECK(run->status() == job_status::succeeded);
    run->on_complete(completion{[&](job_status status) noexcept {
      if (status == job_status::succeeded)
        ++completed;
    }});
    CHECK(completed == i + 1);
    CHECK_FALSE(run->request_cancel());
    CHECK(jobs.drained());
  }
  CHECK(queue.poll() == 0);
  jobs.close();
  CHECK(jobs.submit(*graph).error() == job_error::closed);
}

TEST_CASE("回调重提后消费旧投递保留新一代执行权", "[jobs.baseline]") {
  manual_executor queue{0, 3};
  scheduler jobs{executor_ref{queue}, 1};
  int calls{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++calls; });
  const auto graph = std::move(builder).build();
  REQUIRE(graph);
  const auto copy = *graph;
  auto first = jobs.submit(*graph);
  REQUIRE(first);
  std::optional<job_run> second;
  first->on_complete(completion{[&](job_status) noexcept {
    auto next = jobs.submit(copy);
    if (next)
      second.emplace(*next);
  }});
  CHECK(jobs.pump(1) == 1);
  REQUIRE(second);
  CHECK(first->status() == job_status::succeeded);
  CHECK(queue.poll_n(1) == 1);
  CHECK(calls == 1);
  CHECK_FALSE(second->ready());
  CHECK(jobs.submit(*graph).error() == job_error::busy);

  auto unrelated = queue.reserve_continuation();
  REQUIRE(unrelated);
  jobs.close();
  queue.close();
  CHECK_FALSE(jobs.drained());
  CHECK(queue.poll_n(1) == 1);
  CHECK(second->status() == job_status::succeeded);
  CHECK(calls == 2);
  CHECK(jobs.drained());
  CHECK(queue.state() == executor_state::draining);
  unrelated->reset();
  CHECK(queue.state() == executor_state::stopped);
}

TEST_CASE("续体预留与关闭交错时原子回收整张图", "[jobs.baseline]") {
  manual_executor queue{0, 2};
  int nodes{}, reservations{};
  scheduler* closing{};
  observed_executor executor{queue, work_item{[&]() noexcept {
                               if (++reservations == 2)
                                 closing->close();
                             }}};
  scheduler jobs{executor_ref{executor}, 1};
  closing = &jobs;
  job_graph_builder builder;
  auto a = builder.add([&](job_context&) noexcept { ++nodes; });
  auto b = builder.add([&](job_context&) noexcept { ++nodes; });
  REQUIRE(builder.precede(a, b));
  const auto graph = std::move(builder).build();
  REQUIRE(graph);
  CHECK(jobs.submit(*graph).error() == job_error::closed);
  CHECK(reservations == 2);
  CHECK(jobs.drained());
  CHECK(queue.poll() == 0);
  CHECK(nodes == 0);

  // 重试同一张两批次图同时检查 Busy 和两个真实席位都已归还。
  scheduler other{executor_ref{queue}, 1};
  auto retry = other.submit(*graph);
  REQUIRE(retry);
  CHECK(queue.poll() == 1);
  CHECK(queue.poll() == 1);
  CHECK(retry->status() == job_status::succeeded);
  CHECK(nodes == 2);
  CHECK(other.drained());
  queue.close();
  CHECK(other.submit(*graph).error() == job_error::closed);
}

TEST_CASE("预留期间替换宿主图句柄仍只接管入口处的图", "[jobs.consistency]") {
  int first_calls{}, second_calls{};
  job_graph_builder a, b;
  a.add([&](job_context&) noexcept { ++first_calls; });
  b.add([&](job_context&) noexcept { ++second_calls; });
  auto first = std::move(a).build(), second = std::move(b).build();
  REQUIRE(first);
  REQUIRE(second);
  auto argument = *first;
  manual_executor queue{0, 1};
  observed_executor executor{queue, work_item{[&]() noexcept { argument = *second; }}};
  scheduler jobs{executor_ref{executor}};
  auto run = jobs.submit(argument);
  REQUIRE(run);
  auto conflict = execute_inline(*first);
  CHECK_FALSE(conflict);
  if (!conflict)
    CHECK(conflict.error() == job_error::busy);
  auto independent = execute_inline(argument);
  CHECK(independent);
  CHECK(queue.poll() == 1);
  CHECK(first_calls == 1);
  CHECK(second_calls == 1);
  CHECK(run->status() == job_status::succeeded);
  CHECK(jobs.drained());
}

TEST_CASE("普通队列已满仍能通过续体席位接纳图", "[jobs.baseline]") {
  manual_executor queue{1, 1};
  scheduler jobs{executor_ref{queue}};
  int ordinary{}, nodes{};
  REQUIRE(queue.try_post(work_item{[&]() noexcept { ++ordinary; }}));
  work_item extra{[]() noexcept {}};
  CHECK(queue.try_post(std::move(extra)).error() == submit_error::full);
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++nodes; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  CHECK(queue.poll() == 2);
  CHECK(ordinary == 1);
  CHECK(nodes == 1);
  CHECK(run->status() == job_status::succeeded);
  CHECK(jobs.drained());
}

TEST_CASE("保留历史句柄和旧投递时仍能锁外释放图捕获", "[jobs.baseline]") {
  manual_executor queue{0, 1};
  scheduler jobs{executor_ref{queue}};
  std::optional<job_run> history;
  struct capture {
    std::optional<job_run>& history;
    bool& observed_terminal;
    ~capture() { observed_terminal = history && history->ready(); }
  };
  bool observed_terminal{};
  std::weak_ptr<capture> captured;
  {
    job_graph_builder builder;
    auto owner = std::make_shared<capture>(history, observed_terminal);
    captured = owner;
    builder.add([owner = std::move(owner)](job_context&) noexcept { (void)owner; });
    auto graph = std::move(builder).build();
    REQUIRE(graph);
    auto run = jobs.submit(*graph);
    REQUIRE(run);
    history = *run;
  }
  SECTION("宿主协助先完成图") {
    CHECK(jobs.pump(1) == 1);
    CHECK(history->status() == job_status::succeeded);
  }
  SECTION("取消先于后端认领") {
    CHECK(history->request_cancel());
    CHECK(history->status() == job_status::cancelled);
  }
  CHECK(captured.expired());
  CHECK(observed_terminal);
  CHECK_FALSE(jobs.drained());
  CHECK(queue.poll() == 1);
  CHECK(jobs.drained());
}

TEST_CASE("登记期间观察完成回调的迁移，最终销毁可重入查询", "[jobs.baseline]") {
  manual_executor queue{0, 1};
  scheduler jobs{executor_ref{queue}};
  job_graph_builder builder;
  builder.add([](job_context&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  struct observation {
    const job_run& run;
    bool registering{};
    bool saw_terminal_during_registration{};
    int calls{}, released_after_terminal{};
  } observed{*run};
  struct observer {
    observation& state;
    bool owns = true;
    explicit observer(observation& state) noexcept : state(state) {}
    observer(observer&& source) noexcept
        : state(source.state), owns(std::exchange(source.owns, false)) {}
    ~observer() {
      if (owns)
        state.released_after_terminal += state.run.ready();
      else if (state.registering)
        state.saw_terminal_during_registration |= state.run.ready();
    }
    void operator()(job_status) noexcept { ++state.calls; }
  };
  completion cb{observer{observed}};
  observed.registering = true;
  run->on_complete(std::move(cb));
  observed.registering = false;
  CHECK_FALSE(observed.saw_terminal_during_registration);
  CHECK(queue.poll() == 1);
  CHECK(observed.calls == 1);
  CHECK(observed.released_after_terminal == 1);
  CHECK(jobs.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("观察到手动运行的终态后可以读取节点结果", "[jobs.consistency]") {
  scheduler jobs{manual_drive};
  int output{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { output = 42; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  std::jthread worker{[&] { (void)jobs.pump(*run, 1); }};
  REQUIRE(run->wait().value() == job_status::succeeded);
  CHECK(output == 42);
  worker.join();
  CHECK(jobs.drained());
}

TEST_CASE("并发登记与取消交错时每个观察者只收到一次终态", "[jobs.baseline]") {
  manual_executor queue{0, 1};
  scheduler jobs{executor_ref{queue}};
  job_graph_builder builder;
  builder.add([](job_context&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  std::array<std::atomic<unsigned>, 32> deliveries{};
  auto observe = [&](std::size_t i) {
    run->on_complete(completion{[&, i](job_status status) noexcept {
      if (status == job_status::cancelled && run->ready())
        ++deliveries[i];
    }});
  };

  std::barrier start{3};
  auto register_range = [&](std::size_t first, std::size_t end) {
    observe(first);
    start.arrive_and_wait();
    for (auto i = first + 1; i < end; ++i)
      observe(i);
  };
  std::jthread left{register_range, 0, deliveries.size() / 2};
  std::jthread right{register_range, deliveries.size() / 2, deliveries.size()};
  start.arrive_and_wait();
  CHECK(run->request_cancel());
  left.join();
  right.join();
  for (const auto& count : deliveries)
    CHECK(count.load() == 1);
  CHECK(queue.poll() == 1);
  CHECK(jobs.drained());
}

TEST_CASE("两个 Scheduler 并发提交同一张图只有一方取得执行权", "[jobs.baseline]") {
  std::barrier start{2};
  manual_executor left_queue{0, 1}, right_queue{0, 1};
  scheduler a{executor_ref{left_queue}}, b{executor_ref{right_queue}};
  int calls{};
  job_graph_builder builder;
  builder.add([&](job_context&) noexcept { ++calls; });
  const auto graph = std::move(builder).build();
  REQUIRE(graph);
  std::optional<caors::result<job_run, job_error>> first;
  std::jthread worker{[&] {
    start.arrive_and_wait();
    first.emplace(a.submit(*graph));
  }};
  start.arrive_and_wait();
  const auto second = b.submit(*graph);
  worker.join();
  REQUIRE(first);
  REQUIRE(bool(*first) != bool(second));
  const auto& loser = *first ? second : *first;
  const auto& winner = *first ? *first : second;
  CHECK(loser.error() == job_error::busy);
  auto& losing_queue = *first ? right_queue : left_queue;
  CHECK(losing_queue.reserve_continuation());
  CHECK(left_queue.poll() + right_queue.poll() == 1);
  CHECK(calls == 1);
  CHECK((*winner).status() == job_status::succeeded);
  CHECK(a.drained());
  CHECK(b.drained());
}

TEST_CASE("终态发布后允许同步晚登记，在途完成交付仍计入排空", "[jobs.baseline]") {
  manual_executor queue{0, 1};
  scheduler jobs{executor_ref{queue}};
  job_graph_builder builder;
  builder.add([](job_context&) noexcept {});
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto run = jobs.submit(*graph);
  REQUIRE(run);
  std::latch delivering{1}, release{1};
  int early{}, other{}, late{};
  std::thread::id late_thread;
  run->on_complete(completion{[&](job_status) noexcept {
    ++early;
    delivering.count_down();
    release.wait();
  }});
  run->on_complete(completion{[&](job_status) noexcept { ++other; }});
  std::jthread worker{[&] { queue.poll(); }};
  delivering.wait();
  CHECK(run->ready());
  CHECK_FALSE(jobs.drained());
  run->on_complete(completion{[&](job_status status) noexcept {
    if (status == run->status())
      ++late;
    late_thread = std::this_thread::get_id();
  }});
  CHECK(late == 1);
  CHECK(late_thread == std::this_thread::get_id());
  release.count_down();
  worker.join();
  CHECK(early == 1);
  CHECK(other == 1);
  CHECK(jobs.drained());
}
#endif
} // namespace

TEST_CASE("节点观测分离依赖就绪、排队和执行，运行退役后释放观察器", "[jobs.baseline]") {
  using namespace caors::jobs;
  struct observer final : job_observer {
    job_sample records[2]{};
    void completed(const job_sample& sample) noexcept override { records[sample.node] = sample; }
  };
  job_graph_builder builder;
  auto a = builder.add([](job_context&) noexcept {});
  auto b = builder.add([](job_context&) noexcept {});
  REQUIRE(builder.precede(a, b));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto target = std::make_shared<observer>();
  auto status = execute_inline(*graph, {.observer = target, .measure_waits = true});
  REQUIRE(status);
  REQUIRE(target.use_count() == 1);
  const auto& first = target->records[a];
  const auto& next = target->records[b];
  CHECK(first.has_wait_times);
  CHECK(first.ready == first.admitted);
  CHECK(first.ready <= first.begin);
  CHECK(first.end >= first.begin);
  CHECK(next.admitted == first.admitted);
  CHECK(next.ready >= first.end);
  CHECK(next.begin >= next.ready);
  REQUIRE(execute_inline(*graph, {.observer = target}));
  CHECK_FALSE(next.has_wait_times);
  CHECK(next.admitted == next.begin);
  CHECK(next.ready == next.begin);
}
