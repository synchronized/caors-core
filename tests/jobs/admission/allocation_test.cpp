// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/scheduler.h"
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
using namespace caors::execution;

bool sweep(bool automatic) {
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
    calls = 0;
    const auto before = live_blocks;
    attempts = 0;
    fail_at = n;
    try {
      auto run = jobs.submit(*graph);
      fail_at = 0;
      if (!run || attempts >= n || !attempts)
        return false;
      jobs.pump(2);
      queue.poll();
      std::printf("%s: %zu\n", automatic ? "automatic" : "manual", attempts);
      return calls == 2 && run->status() == job_status::succeeded && jobs.drained();
    } catch (const std::bad_alloc&) {
      fail_at = 0;
    }
    if (live_blocks != before || !jobs.drained() || queue.poll() || calls)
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
} // namespace
#endif

int main() {
#if CAORS_HAS_EXCEPTIONS
  std::set_terminate([] {
    std::fprintf(stderr, "terminate at allocation %zu/%zu\n", attempts, fail_at);
    std::abort();
  });
  return sweep(false) && sweep(true) ? 0 : 1;
#else
  return 77;
#endif
}
