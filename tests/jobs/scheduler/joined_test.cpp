// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/parallel.h"
#include <algorithm>
#include <array>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors::jobs;
TEST_CASE("同一图逐次配置子图预算，默认拒绝动态接纳", "[jobs.joined.budget]") {
  job_graph_builder cb;
  int calls{};
  cb.add([&](job_context&) noexcept { ++calls; });
  auto child = std::move(cb).build().value();
  bool accepted{};
  job_error refusal{};
  job_graph_builder b;
  b.add([&](job_context& ctx) noexcept {
    auto attempt = ctx.spawn_joined(child);
    accepted = attempt.has_value();
    if (!attempt)
      refusal = attempt.error();
  });
  auto graph = std::move(b).build().value();
  scheduler s{manual_drive};
  auto first = s.submit(graph);
  REQUIRE(first);
  REQUIRE(s.pump(1) == 1);
  CHECK(first->status() == job_status::succeeded);
  CHECK_FALSE(accepted);
  CHECK(refusal == job_error::full);
  CHECK(calls == 0);
  auto next = s.submit(
      graph,
      job_run_options{.subgraphs = {.max_live_nodes = 1, .max_total_nodes = 1, .max_depth = 1}});
  REQUIRE(next);
  REQUIRE(s.pump(2) == 2);
  CHECK(accepted);
  CHECK(calls == 1);
  CHECK(next->status() == job_status::succeeded);
}
TEST_CASE("累计子图额度用尽时拒绝第二个子图且后续运行重新计费", "[jobs.joined.budget]") {
  unsigned calls{};
  job_graph_builder children;
  children.add([&](job_context&) noexcept { ++calls; });
  auto child = std::move(children).build().value();
  bool first{};
  bool exhausted{};
  job_graph_builder parent;
  parent.add([&](job_context& ctx) noexcept {
    first = ctx.spawn_joined(child).has_value();
    auto second = ctx.spawn_joined(child);
    exhausted = !second && second.error() == job_error::full;
  });
  auto graph = std::move(parent).build().value();
  scheduler jobs{manual_drive};
  for (unsigned run = 1; run <= 2; ++run) {
    first = exhausted = false;
    auto submitted = jobs.submit(
        graph,
        job_run_options{.subgraphs = {.max_live_nodes = 2, .max_total_nodes = 1, .max_depth = 1}});
    REQUIRE(submitted);
    REQUIRE(jobs.pump(3) == 2);
    CHECK(submitted->status() == job_status::succeeded);
    CHECK(first);
    CHECK(exhausted);
    CHECK(calls == run);
  }
}

TEST_CASE("父回调接纳子图后才收尾，定向预算覆盖子图", "[jobs.joined]") {
  job_graph_builder b;
  int phase{};
  bool accepted{};
  auto parent = b.add([&](job_context& ctx) noexcept {
    (void)ctx.scratch_resource();
    accepted = parallel_for_joined(ctx, 2, 1, [&](job_context&, index_range) noexcept {
                 ++phase;
               }).has_value();
    phase = 10;
  });
  auto after = b.add([&](job_context&) noexcept { phase *= 2; });
  REQUIRE(b.precede(parent, after));
  auto graph = std::move(b).build();
  REQUIRE(graph);
  scheduler s{manual_drive};
  int unrelated{};
  job_graph_builder other;
  other.add([&](job_context&) noexcept { ++unrelated; });
  auto elsewhere = std::move(other).build();
  REQUIRE(elsewhere);
  auto independent = s.submit(*elsewhere);
  auto run = s.submit(*graph, job_run_options{{2, 2, 1}});
  REQUIRE(run);
  s.close();
  REQUIRE(s.pump(*run, 1).value() == 1);
  REQUIRE(accepted);
  CHECK(phase == 10);
  REQUIRE(s.pump(*run, 2).value() == 2);
  CHECK(phase == 12);
  REQUIRE(s.pump(*run, 1).value() == 1);
  CHECK(phase == 24);
  CHECK(run->status() == job_status::succeeded);
  CHECK(unrelated == 0);
  REQUIRE(independent);
  REQUIRE(s.pump(1) == 1);
  CHECK(s.drained());
}
TEST_CASE("父失败回收未发布子图，接纳预算不足无执行", "[jobs.joined]") {
  int calls{};
  job_graph_builder cb;
  cb.add([&](job_context&) noexcept { ++calls; });
  auto child = std::move(cb).build();
  REQUIRE(child);
  const bool enough = GENERATE(false, true);
  bool accepted{};
  job_graph_builder pb;
  pb.add([&](job_context& ctx) noexcept {
    accepted = ctx.spawn_joined(*child).has_value();
    ctx.fail();
  });
  auto parent = std::move(pb).build();
  REQUIRE(parent);
  CHECK(execute_inline(*parent, job_run_options{{1, enough ? 1u : 0u, 1}}).value() ==
        job_status::failed);
  CHECK(accepted == enough);
  CHECK(calls == 0);
  CHECK(execute_inline(*child).value() == job_status::succeeded);
}
TEST_CASE("自动子图取消等待未消费的执行轮次排空", "[jobs.joined]") {
  caors::manual_executor q{0, 4};
  scheduler s{caors::executor_ref{q}, 1, 1};
  int called{};
  bool accepted{};
  job_graph_builder b;
  b.add([&](job_context& ctx) noexcept {
    accepted = parallel_for_joined(ctx, 1, 1, [&](job_context&, index_range) noexcept {
                 ++called;
               }).has_value();
  });
  auto g = std::move(b).build();
  REQUIRE(g);
  auto run = s.submit(*g, job_run_options{{1, 1, 1}});
  REQUIRE(run);
  REQUIRE(q.poll_n(1) == 1);
  REQUIRE(accepted);
  REQUIRE(run->request_cancel());
  CHECK(run->status() == job_status::cancelled);
  while (!s.drained())
    REQUIRE(q.poll() > 0);
  CHECK(called == 0);
}

TEST_CASE("给定深度外的孙图拒绝，父回调退出后才运行子图并向后继发布", "[jobs.joined]") {
  int stage = 0;
  bool rejected = false;
  job_graph_builder gb;
  gb.add([&](job_context&) noexcept { stage = -1; });
  auto grand = std::move(gb).build().value();
  job_graph_builder cb;
  cb.add([&](job_context& ctx) noexcept {
    auto attempt = ctx.spawn_joined(grand);
    rejected = !attempt && attempt.error() == job_error::full;
    stage = stage == 1 ? 2 : -1;
  });
  auto child = std::move(cb).build().value();
  job_graph_builder pb;
  auto parent = pb.add([&](job_context& ctx) noexcept {
    auto accepted = ctx.spawn_joined(child);
    if (accepted)
      stage = 1;
  });
  auto next = pb.add([&](job_context&) noexcept { stage = stage == 2 ? 3 : -1; });
  REQUIRE(pb.precede(parent, next));
  auto graph = std::move(pb).build().value();
  scheduler s{manual_drive};
  auto run = s.submit(graph, job_run_options{{4, 4, 1}});
  REQUIRE(run);
  s.close();
  CHECK(s.pump(3) == 3);
  CHECK(stage == 3);
  CHECK(rejected);
  CHECK(s.drained());
  REQUIRE(execute_inline(grand));
  CHECK(stage == -1);
}

TEST_CASE("三种调度驱动下分块子图只处理一次尾块，父后继可见所有结果", "[jobs.joined]") {
  for (int backend = 0; backend < 3; ++backend) {
    caors::manual_executor queue{0, 32};
    scheduler manual{manual_drive}, automatic{caors::executor_ref{queue}, 1};
    auto persistent = scheduler::with_drivers(caors::driver_executor_ref{queue}, {1, 1, 1});
    REQUIRE(persistent);
    auto& owner = backend == 0 ? manual : backend == 1 ? automatic : **persistent;
    std::array<unsigned, 7> values{};
    bool submitted = false, complete = false;
    job_graph_builder builder;
    auto parent = builder.add([&](job_context& ctx) noexcept {
      submitted = bool(
          parallel_for_joined(ctx, values.size(), 3, [&](job_context&, index_range block) noexcept {
            for (auto i = block.first; i < block.last; ++i)
              ++values[i];
          }));
    });
    auto after = builder.add([&](job_context&) noexcept {
      complete = std::ranges::all_of(values, [](unsigned v) { return v == 1; });
    });
    REQUIRE(builder.precede(parent, after));
    auto graph = std::move(builder).build().value();
    auto run = owner.submit(graph, job_run_options{{16, 16, 1}});
    REQUIRE(run);
    for (int i = 0; i < 32 && !run->ready(); ++i) {
      if (backend == 0)
        owner.pump(1);
      else
        queue.poll_n(1);
    }
    REQUIRE(run->ready());
    CHECK(submitted);
    CHECK(complete);
    CHECK(run->status() == job_status::succeeded);
    (*persistent)->close();
    queue.poll();
  }
}

} // namespace
