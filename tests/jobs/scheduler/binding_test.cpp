// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/parallel.h"
#include "caors/jobs/scheduler.h"
#include <catch2/catch_all.hpp>
#include <memory_resource>
#include <vector>

namespace {
using namespace caors::jobs;

template <class T>
concept accepts_int_graph =
    requires(scheduler& s, const job_graph_for<int>& graph, run_binding<T> binding) {
      s.submit(graph, std::move(binding));
    };
static_assert(accepts_int_graph<int> && !accepts_int_graph<long>);

TEST_CASE("有限持续席位推进任意长链，执行器关闭后继续兑现", "[jobs.driver]") {
  caors::manual_executor executor{0, 0};
  auto owner = scheduler::with_drivers(caors::driver_executor_ref{executor}, {2, 1, 1});
  REQUIRE(owner);
  job_graph_builder b;
  unsigned calls{};
  for (unsigned i = 0; i < 12; ++i) {
    const auto id = b.add([&](job_context&) noexcept { ++calls; });
    if (i)
      REQUIRE(b.precede(id - 1, id));
  }
  auto graph = std::move(b).build();
  REQUIRE(graph);
  auto run = (*owner)->submit(*graph);
  REQUIRE(run);
  (*owner)->close();
  executor.close();
  REQUIRE(executor.poll() == 1);
  CHECK(calls == 2);
  while (!run->ready())
    REQUIRE(executor.poll() == 1);
  CHECK(calls == 12);
  CHECK((*owner)->drained());
  CHECK(executor.state() == caors::executor_state::stopped);
}
TEST_CASE("同图多次执行可更换参数，拒绝接纳保留只移动参数", "[jobs.binding]") {
  using value = std::unique_ptr<int>;
  int seen{};
  job_graph_builder_for<value> builder;
  builder.add([&](job_context&, const value& v) noexcept { seen = *v; });
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  auto first = run_binding<value>::own(std::make_unique<int>(4));
  auto next = run_binding<value>::own(std::make_unique<int>(9));
  scheduler s{manual_drive};
  auto history = s.submit(*graph, std::move(first));
  REQUIRE(history);
  CHECK_FALSE(first);
  REQUIRE(execute_inline(*graph, std::move(next)).error() == job_error::busy);
  CHECK(next);
  caors::manual_executor host{1, 4};
  scheduler automatic{caors::executor_ref{host}, 1};
  auto persistent = scheduler::with_drivers(caors::driver_executor_ref{host}, {1, 1, 1});
  REQUIRE(persistent);
  for (auto* owner : {&s, &automatic, persistent->get()}) {
    REQUIRE(owner->submit(*graph, std::move(next)).error() == job_error::busy);
    REQUIRE(next);
  }
  (*persistent)->close();
  host.poll();
  REQUIRE(s.pump(1) == 1);
  CHECK(seen == 4);
  REQUIRE(execute_inline(*graph, std::move(next)).value() == job_status::succeeded);
  CHECK(seen == 9);
  CHECK_FALSE(next);
  CHECK(history->ready());
}

TEST_CASE("自动驱动借用参数，持有历史句柄不保活拥有的参数", "[jobs.binding]") {
  std::weak_ptr<int> retired;
  using value = std::shared_ptr<int>;
  job_graph_builder_for<value> b;
  b.add([](job_context&, const value& v) noexcept { ++*v; });
  auto graph = std::move(b).build();
  REQUIRE(graph);
  caors::manual_executor executor{1};
  scheduler s{caors::executor_ref{executor}};
  auto value_ptr = std::make_shared<int>(7);
  retired = value_ptr;
  auto borrowed = run_binding<value>::borrow(std::cref(value_ptr));
  auto first = s.submit(*graph, std::move(borrowed));
  REQUIRE(first);
  executor.poll_n(1);
  CHECK(*value_ptr == 8);
  auto owned = run_binding<value>::own(std::move(value_ptr));
  auto second = s.submit(*graph, std::move(owned));
  REQUIRE(second);
  executor.poll_n(1);
  CHECK(retired.expired());
  CHECK(first->ready());
  CHECK(second->ready());
}
TEST_CASE("组合分块片段使用父图端点并覆盖尾块", "[jobs.algorithms]") {
  job_graph_builder builder;
  std::array<int, 5> values{};
  auto before = builder.add([&](job_context&) noexcept { values.fill(1); });
  auto fragment = add_parallel_for_blocks(builder, values.size(), 2,
                                          [&](job_context&, index_range block) noexcept {
                                            for (auto i = block.first; i < block.last; ++i)
                                              ++values[i];
                                          });
  REQUIRE(fragment);
  REQUIRE(builder.precede(before, fragment->entry));
  int total{};
  auto after = builder.add([&](job_context&) noexcept {
    for (auto n : values)
      total += n;
  });
  REQUIRE(builder.precede(fragment->exit, after));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  REQUIRE(execute_inline(*graph).value() == job_status::succeeded);
  CHECK(total == 10);
  CHECK(partition_grain(5, 2).value() == 3);
  CHECK(partition_grain(0, 0).error() == job_error::invalid);
}
TEST_CASE("归约片段依赖上游逐元素变换，空输入写出初值", "[jobs.algorithms]") {
  std::array<int, 5> data{};
  const auto n = GENERATE(0u, 5u);
  job_graph_builder builder;
  auto fill = add_parallel_for(builder, n, 2,
                               [&](std::size_t i) noexcept { data[i] = static_cast<int>(i + 1); });
  REQUIRE(fill);
  int sum{};
  auto reduce = add_parallel_reduce(builder, std::span<const int>{data}.first(n), 2, 7, sum,
                                    [](int a, int b) noexcept { return a + b; });
  REQUIRE(reduce);
  REQUIRE(builder.precede(fill->exit, reduce->entry));
  auto graph = std::move(builder).build();
  REQUIRE(graph);
  REQUIRE(execute_inline(*graph).value() == job_status::succeeded);
  CHECK(sum == (n ? 22 : 7));
}
TEST_CASE("前缀扫描原位输出及区间重叠检查", "[jobs.algorithms]") {
  scheduler s{manual_drive};
  std::array<int, 5> values{1, 2, 3, 4, 5};
  auto sum = [](int a, int b) noexcept { return a + b; };
  const auto mode = GENERATE(scan_mode::inclusive, scan_mode::exclusive);
  auto run = parallel_scan(s, std::span{values}, std::span{values}, 2, 10, mode, sum);
  REQUIRE(run);
  while (!run->ready())
    REQUIRE(s.pump(1) == 1);
  const std::array<int, 5> expected = mode == scan_mode::inclusive ? std::array{11, 13, 16, 20, 25}
                                                                   : std::array{10, 11, 13, 16, 20};
  CHECK(values == expected);
  auto scale = [](int x) noexcept { return x * 2; };
  CHECK(parallel_transform(s, std::span{values}.first(4), std::span{values}.last(4), 2, scale)
            .error() == job_error::invalid);
  auto transform = parallel_transform(s, std::span{values}, std::span{values}, 2, scale);
  REQUIRE(transform);
  while (!transform->ready())
    REQUIRE(s.pump(1) == 1);
  CHECK(values.front() == 2 * expected.front());
  int out{};
  auto reduce = parallel_transform_reduce(s, std::span{values}, 2, 1, out, scale, sum);
  REQUIRE(reduce);
  while (!reduce->ready())
    REQUIRE(s.pump(1) == 1);
  int result = 1;
  for (auto v : expected)
    result += 4 * v;
  CHECK(out == result);
}
TEST_CASE("分块内取消可见且不再执行后续块", "[jobs.algorithms]") {
  scheduler s{manual_drive};
  job_run* running{};
  unsigned blocks{};
  bool stopped{};
  auto run = parallel_for_blocks(s, 7, 3, [&](job_context& ctx, index_range range) noexcept {
    ++blocks;
    std::pmr::vector<unsigned> scratch{&ctx.scratch_resource()};
    scratch.resize(range.last - range.first);
    running->request_cancel();
    stopped = ctx.stop_requested() && !scratch.empty();
  });
  REQUIRE(run);
  running = &*run;
  s.pump(10);
  CHECK(blocks == 1);
  CHECK(stopped);
  CHECK(run->status() == job_status::cancelled);
  CHECK(s.drained());
}

} // namespace
