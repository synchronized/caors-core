// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/patch.h"
#include "caors/diagnostics/log_buffer.h"
#include "caors/diagnostics/log_route.h"
#include "caors/execution/thread_pool.h"
#include "caors/integration/jobs_diagnostics.h"
#include "caors/jobs/scheduler.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using clock_type = std::chrono::steady_clock;

void require(bool success) {
  if (!success)
    std::abort();
}

template <class F> void measure(std::string_view name, int iterations, F run) {
  run();
  const auto start = clock_type::now();
  for (int i = 0; i < iterations; ++i)
    run();
  const auto us = std::chrono::duration<double, std::micro>(clock_type::now() - start).count();
  std::cout << name << " us_per_iteration=" << us / iterations << '\n';
}

void measure_values() {
  using namespace caors;
  std::vector<sequence_element> items(1024, {{}, value{42}});
  const auto shared = value::sequence(sequence_mode::positional, items).value();
  const auto original =
      value::record({}, std::array{record_field{"large", shared}, record_field{"n", value{1}}})
          .value();
  const value_patch patch{{{property_step{"n"}}, replace_value{value{2}}}};
  const auto updated = apply_patch(original, patch).value();
  require(updated.find_field("large")->content.as_sequence() == shared.as_sequence());
  measure("value.copy_shared", 100000, [&] {
    const value copy{original};
    require(copy.as_record() == original.as_record());
  });
  measure("value.patch_leaf", 10000, [&] {
    const auto applied = apply_patch(original, patch);
    require(applied && *applied == updated);
  });
  measure("value.diff_leaf", 10000, [&] { require(diff(original, updated).size() == 1); });
}

void measure_logging() {
  using namespace caors::diagnostics;
  struct consumer final : log_sink {
    std::size_t count{};
    void write(const log_record& record) override { count += record.text.size(); }
  } sink;
  constexpr log_emitter emitter{"bench.frame"};
  auto buffer = std::make_shared<log_buffer>(1, 64);
  auto route = std::make_shared<log_route>(buffer, log_level::info);
  set_default_log_route(route);
  bound_logger bound{"bench.frame", route};
  constexpr int iterations = 100000;
  measure("log.filtered", iterations, [&] {
    emitter.write({log_level::debug, "bench"}, []() -> const char* { std::abort(); });
  });
  measure("log.default_enqueue_drain", iterations, [&] {
    emitter.write_text({log_level::info, "bench"}, "tick");
    require(buffer->drain(sink) == 1);
  });
  measure("log.bound_enqueue_drain", iterations, [&] {
    bound.write_text({log_level::info, "bench"}, "tick");
    require(buffer->drain(sink) == 1);
  });
  set_default_log_route({});
  require(route->close() && buffer->flushed(buffer->close()) && !buffer->dropped());
  require(sink.count == 8U * (iterations + 1));
}

void measure_profile() {
  using namespace caors;
  jobs::job_graph_builder builder;
  const auto a = builder.add([](jobs::job_context&) noexcept {});
  const auto b = builder.add([](jobs::job_context&) noexcept {});
  require(bool(builder.precede(a, b)));
  const auto graph = std::move(builder).build().value();
  auto observer = std::make_shared<integration::job_trace>();
  jobs::job_run_options options;
  auto run = [&] {
    require(jobs::execute_inline(graph, options).value() == jobs::job_status::succeeded);
  };
  measure("jobs.profile.off", 10000, run);
  options.observer = observer;
  measure("jobs.profile.execution", 10000, run);
  options.measure_waits = true;
  measure("jobs.profile.waits", 10000, run);
  require(observer->snapshot().executed.value == 40004);
}

void measure_graph(std::size_t workers) {
  using namespace caors;
  constexpr std::size_t width = 64;
  constexpr int iterations = 1000;
  std::array<std::uint32_t, width> results{};
  auto compute = [](std::uint32_t seed) {
    for (int i = 0; i < 4096; ++i)
      seed = seed * 1664525u + 1013904223u;
    return seed;
  };
  caors::thread_pool pool{{.worker_count = workers, .continuation_capacity = 128}};
  jobs::scheduler scheduler{caors::executor_ref{pool}, 8, workers};
  jobs::job_graph_builder builder;
  std::uint64_t sum{};
  const auto join = builder.add([&](jobs::job_context&) noexcept {
    sum = 0;
    for (auto x : results)
      sum += x;
  });
  std::uint64_t expected{};
  for (std::size_t i = 0; i < width; ++i) {
    expected += compute(static_cast<std::uint32_t>(i));
    auto node = builder.add([&, i](jobs::job_context&) noexcept {
      results[i] = compute(static_cast<std::uint32_t>(i));
    });
    require(builder.precede(node, join).has_value());
  }
  auto graph = std::move(builder).build().value();
  auto run_once = [&] {
    auto run = scheduler.submit(graph).value();
    require(run.wait().value() == jobs::job_status::succeeded && sum == expected);
  };
  run_once();
  std::array<double, iterations> samples{};
  const auto start = clock_type::now();
  for (auto& us : samples) {
    const auto submitted = clock_type::now();
    run_once();
    us = std::chrono::duration<double, std::micro>(clock_type::now() - submitted).count();
  }
  const double seconds = std::chrono::duration<double>(clock_type::now() - start).count();
  std::sort(samples.begin(), samples.end());
  std::cout << "workers=" << workers << " jobs.fan_in_64 graphs_per_second=" << iterations / seconds
            << " us_per_iteration=" << seconds * 1e6 / iterations
            << " p95_us=" << samples[iterations * 95 / 100 - 1]
            << " p99_us=" << samples[iterations * 99 / 100 - 1] << '\n';
  scheduler.close();
  pool.close();
  require(pool.join());
}
} // namespace

int main() {
  measure_values();
  measure_logging();
  measure_profile();
  measure_graph(1);
  measure_graph(2);
  measure_graph(4);
}
