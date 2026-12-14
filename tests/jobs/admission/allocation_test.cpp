// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>

#if CAORS_HAS_EXCEPTIONS
namespace {
thread_local std::size_t fail_at{}, attempts{};
thread_local std::ptrdiff_t live_blocks{};
}

void* operator new(std::size_t size) {
  if (fail_at && ++attempts == fail_at)
    throw std::bad_alloc{};
  if (auto* p = std::malloc(size ? size : 1)) {
    ++live_blocks;
    return p;
  }
  throw std::bad_alloc{};
}
void operator delete(void* p) noexcept {
  if (p)
    --live_blocks;
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }

namespace {
using namespace caors::jobs;
using namespace caors;

bool sweep(bool automatic, bool observe = false, bool waits = false) {
  struct sample_counter final : job_observer {
    bool expect_waits{};
    int calls{};
    void completed(const job_sample& sample) noexcept override {
      if (sample.has_wait_times == expect_waits && sample.admitted <= sample.ready &&
          sample.ready <= sample.begin && sample.begin <= sample.end)
        ++calls;
    }
  };
  auto counter = std::make_shared<sample_counter>();
  job_run_options options;
  if (observe) {
    options.observer = counter;
    counter->expect_waits = waits;
    options.measure_waits = waits;
  }
  int calls{};
  job_graph_builder builder;
  auto count = [&](job_context&) noexcept { ++calls; };
  const auto a = builder.add(count), b = builder.add(count);
  if (!builder.precede(a, b))
    return false;
  auto graph = std::move(builder).build();
  if (!graph)
    return false;

  for (std::size_t n = 1;; ++n) {
    manual_executor queue{0, 2};
    scheduler manual{manual_drive}, driven{executor_ref{queue}, 1};
    auto& jobs = automatic ? driven : manual;
    counter->calls = 0;
    calls = 0;
    const auto before = live_blocks;
    attempts = 0;
    fail_at = n;
    try {
      auto run = jobs.submit(*graph, options);
      fail_at = 0;
      if (!run || attempts >= n || !attempts)
        return false;
      jobs.pump(2);
      queue.poll();
      std::printf("%s: %zu\n", automatic ? "automatic" : "manual", attempts);
      return counter->calls == (observe ? 2 : 0) && calls == 2 &&
             run->status() == job_status::succeeded && jobs.drained();
    } catch (const std::bad_alloc&) {
      fail_at = 0;
    }
    if (counter->calls || live_blocks != before || !jobs.drained() || queue.poll() || calls)
      return false;
    // 同图同调度器重试，两批次刚好占满两个席位，可检测遗留 Busy 和许可。
    auto retry = jobs.submit(*graph);
    if (!retry)
      return false;
    jobs.pump(2);
    queue.poll();
    if (calls != 2 || retry->status() != job_status::succeeded || !jobs.drained())
      return false;
  }
}
// 构建片段和并入父图时分别可能分配。失败后原拓扑仍能依序执行，重试只追加一次。
bool sweep_fragment() {
  const auto before = live_blocks;
  for (std::size_t n = 1;; ++n) {
    if (live_blocks != before)
      return false;
    unsigned mask{};
    job_graph_builder builder;
    auto first = builder.add([&](job_context&) noexcept { mask = 1; });
    auto append = [&] {
      return add_parallel_for_blocks(builder, 5, 2, [&](job_context&, index_range range) noexcept {
        for (auto i = range.first; i < range.last; ++i)
          mask |= 2u << i;
      });
    };
    bool injected{};
    job_fragment part{};
    attempts = 0;
    fail_at = n;
    try {
      auto result = append();
      fail_at = 0;
      if (!result || !attempts || attempts >= n)
        return false;
      part = *result;
    } catch (const std::bad_alloc&) {
      fail_at = 0;
      injected = true;
      auto retry = append();
      if (!retry)
        return false;
      part = *retry;
    }
    if (part.entry != first + 1 || !builder.precede(first, part.entry))
      return false;
    bool published{};
    auto last = builder.add([&](job_context&) noexcept { published = mask == 63; });
    if (!builder.precede(part.exit, last))
      return false;
    auto graph = std::move(builder).build();
    if (!graph || execute_inline(*graph).value() != job_status::succeeded || !published)
      return false;
    if (!injected) {
      std::printf("fragment: %zu\n", attempts);
      return true;
    }
  }
}

// 覆盖生命周期登记和最后一次活动列表扩容，确保失败时尚未移交参数。
bool sweep_scoped() {
  int calls{};
  job_graph_builder_for<int> builder;
  builder.add([&](job_context&, const int& value) noexcept { calls += value; });
  auto graph = std::move(builder).build().value();
  async_runtime runtime;
  auto& owner = runtime.root_scope();
  for (std::size_t n = 1;; ++n) {
    scheduler jobs{manual_drive};
    auto binding = run_binding<int>::own(1);
    calls = 0;
    const auto before = live_blocks;
    attempts = 0;
    fail_at = n;
    auto job = integration::submit_job(owner, jobs, graph, std::move(binding));
    fail_at = 0;
    if (job) {
      std::printf("scoped: %zu\n", attempts);
      return attempts && attempts < n && !binding && jobs.pump(1) == 1 && calls == 1 &&
             job->retired.ready() && runtime.drained() && jobs.drained();
    }
    auto* reason = std::get_if<submit_error>(&job.error());
    if (!reason || *reason != submit_error::out_of_memory || live_blocks != before ||
        !binding || !runtime.drained() || !jobs.drained() || calls)
      return false;
    auto retry = integration::submit_job(owner, jobs, graph, std::move(binding));
    if (!retry || jobs.pump(1) != 1 || calls != 1 || !runtime.drained() || !jobs.drained())
      return false;
  }
}
// 在 noexcept 节点内部逐点注入分配失败，已接纳的父图应可报告失败并释放子图资源。
bool sweep_joined() {
  for (std::size_t n = 1;; ++n) {
    std::size_t nodes{};
    bool accepted{};
    job_error reason{};
    job_graph_builder builder;
    builder.add([&](job_context& context) noexcept {
      attempts = 0;
      fail_at = n;
      auto result =
          parallel_for_joined(context, 3, 1, [&](job_context&, index_range) noexcept { ++nodes; });
      fail_at = 0;
      accepted = result.has_value();
      if (!accepted) {
        reason = result.error();
        context.fail();
      }
    });
    auto graph = std::move(builder).build().value();
    const auto before = live_blocks;
    const auto status = execute_inline(graph, job_run_options{{3, 3, 1}});
    if (!status || before != live_blocks)
      return false;
    if (accepted)
      return *status == job_status::succeeded && nodes == 3 && attempts < n;
    if (*status != job_status::failed || reason != job_error::out_of_memory || nodes)
      return false;
  }
}
} // namespace
#endif

int main() {
#if CAORS_HAS_EXCEPTIONS
  std::set_terminate([] {
    std::fprintf(stderr, "terminate at allocation %zu/%zu\n", attempts, fail_at);
    std::abort();
  });
  return sweep(false) && sweep(true) && sweep(false, true) && sweep(true, true) &&
                 sweep(false, true, true) && sweep(true, true, true) && sweep_fragment() &&
                 sweep_scoped() && sweep_joined()
             ? 0
             : 1;
#else
  return 77;
#endif
}
