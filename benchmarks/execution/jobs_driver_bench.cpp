// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/jobs/scheduler.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <optional>
#include <thread>
#include <vector>

namespace {
thread_local bool count_allocations{};
thread_local std::size_t allocations{};
}

// 只在独立的计数轮统计提交线程的普通分配；计时轮无需修改计数。
void* operator new(std::size_t size) {
  if (auto* p = std::malloc(size ? size : 1)) {
    if (count_allocations)
      ++allocations;
    return p;
  }
#if CAORS_HAS_EXCEPTIONS
  throw std::bad_alloc{};
#else
  std::abort();
#endif
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {
using namespace caors::jobs;
using namespace caors::execution;
using clock_type = std::chrono::steady_clock;
constexpr std::size_t nodes = 64;
constexpr int warmups = 32, iterations = 256;
enum class shape { chain, wide, fork_join, irregular, mixed };
enum class drive { direct, inline_run, manual, automatic };
constexpr std::array shapes{"chain", "wide", "fork_join", "irregular", "mixed"};
constexpr std::array drives{"direct", "inline", "manual", "automatic"};

void require(bool ok) {
  if (!ok)
    std::abort();
}

struct workload {
  std::array<std::vector<std::size_t>, nodes> parents;
  std::array<unsigned, nodes> rounds{};
  std::array<std::uint32_t, nodes> output{};
  std::uint32_t seed{};

  explicit workload(shape topology) {
    for (std::size_t i = 0; i < nodes; ++i) {
      rounds[i] = topology == shape::mixed && i % 8 == 0 ? 4096 : 32;
      if (i == 0)
        continue;
      auto& p = parents[i];
      switch (topology) {
      case shape::chain:
        p.push_back(i - 1);
        break;
      case shape::wide:
        break;
      case shape::fork_join:
        if (i == nodes - 1) {
          for (std::size_t j = 1; j < i; ++j)
            p.push_back(j);
        } else {
          p.push_back(0);
        }
        break;
      case shape::irregular:
      case shape::mixed:
        p.push_back(i / 2);
        const auto other = (static_cast<std::uint32_t>(i) * 2654435761u) % i;
        if (i % 3 && other != p.front())
          p.push_back(other);
        break;
      }
    }
  }

  void node(std::size_t i) noexcept {
    auto value = seed + static_cast<std::uint32_t>(i);
    for (auto p : parents[i])
      value += output[p];
    for (unsigned r = 0; r < rounds[i]; ++r) {
      value ^= value >> 13;
      value = value * 1664525u + 1013904223u;
    }
    output[i] = value;
  }

  void direct() noexcept {
    for (std::size_t i = 0; i < nodes; ++i)
      node(i);
  }

  job_graph build() {
    job_graph_builder builder;
    for (std::size_t i = 0; i < nodes; ++i) {
      const auto id = builder.add([this, i](job_context&) noexcept { node(i); });
      for (auto p : parents[i])
        require(builder.precede(p, id).has_value());
    }
    return std::move(builder).build().value();
  }
};

struct drivers {
  scheduler manual{manual_drive};
#if CAORS_HAS_BACKGROUND_THREADS
  thread_pool executor{{.worker_count = 2, .queue_capacity = 0, .continuation_capacity = nodes}};
#else
  manual_executor executor{0, nodes};
#endif
  scheduler automatic{executor_ref{executor}, 8, 2};
};

struct sample {
  long long build_ns{}, submit_ns{}, total_ns{};
};
long long elapsed(clock_type::time_point start) {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(clock_type::now() - start).count();
}

sample run_once(workload& work, const job_graph& reused, drivers& host, drive mode, bool rebuild) {
  sample row;
  std::optional<job_graph> fresh;
  const auto start = clock_type::now();
  if (rebuild) {
    fresh.emplace(work.build());
    row.build_ns = elapsed(start);
  }
  const auto& graph = fresh ? *fresh : reused;
  if (mode == drive::direct) {
    work.direct();
  } else if (mode == drive::inline_run) {
    require(execute_inline(graph).value() == job_status::succeeded);
  } else {
    auto& scheduler = mode == drive::manual ? host.manual : host.automatic;
    const auto submitting = clock_type::now();
    auto run = scheduler.submit(graph).value();
    row.submit_ns = elapsed(submitting);
    if (mode == drive::manual) {
      while (!run.ready())
        require(scheduler.pump(run, 8).value() > 0);
    } else {
#if CAORS_HAS_BACKGROUND_THREADS
      require(run.wait().value() == job_status::succeeded);
#else
      while (!run.ready())
        require(host.executor.poll_n(1) > 0);
#endif
    }
    require(run.status() == job_status::succeeded);
  }
  row.total_ns = elapsed(start);
  // 隔离相邻样本。终态之后的自动轮次回收不计入终态延迟。
  if (mode == drive::automatic) {
    while (!host.automatic.drained()) {
#if CAORS_HAS_BACKGROUND_THREADS
      std::this_thread::yield();
#else
      require(host.executor.poll_n(1) > 0);
#endif
    }
  }
  return row;
}

void measure(shape topology, drivers& host) {
  workload work{topology};
  const auto reused = work.build();
  std::array<decltype(work.output), 2> expected;
  for (std::uint32_t seed = 0; seed < expected.size(); ++seed) {
    work.seed = seed;
    work.direct();
    expected[seed] = work.output;
  }
  for (auto mode : {drive::direct, drive::inline_run, drive::manual, drive::automatic}) {
    for (bool rebuild : {false, true}) {
      if (mode == drive::direct && rebuild)
        continue;
      std::array<sample, iterations> samples;
      for (int i = -warmups; i <= iterations; ++i) {
        work.seed = static_cast<unsigned>(i) & 1u;
        work.output.fill(0);
        const bool counting = i == iterations;
        if (counting)
          allocations = 0;
        count_allocations = counting;
        auto row = run_once(work, reused, host, mode, rebuild);
        count_allocations = false;
        require(work.output == expected[work.seed]);
        if (i >= 0 && !counting)
          samples[i] = row;
      }
      for (int i = 0; i < iterations; ++i) {
        const auto& s = samples[i];
        std::printf("%s,%s,%s,%d,%lld,%lld,%lld,%zu\n", shapes[static_cast<int>(topology)],
                    drives[static_cast<int>(mode)], rebuild ? "rebuild" : "reuse", i, s.build_ns,
                    s.submit_ns, s.total_ns, allocations);
      }
    }
  }
}
} // namespace

int main() {
  drivers host;
  std::puts("shape,drive,graph,sample,build_ns,submit_ns,total_ns,caller_new_calls");
  for (auto topology :
       {shape::chain, shape::wide, shape::fork_join, shape::irregular, shape::mixed})
    measure(topology, host);
  return 0;
}
