// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/arena/arena_resource.h"
#include "caors/serialization/json.h"
#include "caors/serialization/json/writer.h"
#include "caors/serialization/messagepack.h"
#include "support/benchmark_support.h"

#include <cstdlib>
#include <iostream>

namespace caors::benchmarks {

void print_allocation_samples() {
  constexpr std::size_t iterations = 1'000;
  benchmark_actor actor{7, 95.5F, true, "Ada"};
  const auto& fixture = frozen_actor_plan();
  const auto host = meta::make_any_ref(fixture.type, actor);
  const auto encoded = serialization::messagepack::encode(fixture.plan, host.as_const()).value();

  std::cout << "\nAllocation samples (iterations: " << iterations << ")\n";

  {
    caors::tracking_resource tracking{&caors::memory::default_resource()};
    serialization::execution_options options{.scratch_resource = &tracking};
    for (std::size_t index = 0; index < iterations; ++index) {
      auto result = fixture.plan.capture(host, options);
      if (result.failed()) {
        std::cerr << "统计计划采集分配失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume_value(result.value());
    }
    print_memory_statistics("serialization.plan_capture.scratch", tracking.statistics(),
                            iterations);
  }

  {
    caors::tracking_resource tracking{&caors::memory::default_resource()};
    {
      caors::containers::string output{caors::memory::allocator<char>{&tracking}};
      output.reserve(benchmark_actor_json.size());
      serialization::json::writer writer{output, {}, &tracking};
      for (std::size_t index = 0; index < iterations; ++index) {
        writer.reset();
        const auto status =
            fixture.plan.write(writer, host.as_const(), {.scratch_resource = &tracking});
        if (status.failed()) {
          std::cerr << "统计冻结计划复用 JSON 缓冲区的分配失败\n";
          std::exit(EXIT_FAILURE);
        }
        consume(static_cast<std::uintptr_t>(output.size()));
      }
    }
    print_memory_statistics("serialization.plan_write_json_reused_buffer.output_and_scratch",
                            tracking.statistics(), iterations);
  }

  {
    caors::tracking_resource tracking{&caors::memory::default_resource()};
    for (std::size_t index = 0; index < iterations; ++index) {
      benchmark_actor target{};
      auto status =
          serialization::json::restore_into(fixture.plan, meta::make_any_ref(fixture.type, target),
                                            benchmark_actor_json, {.scratch_resource = &tracking});
      if (!status) {
        std::cerr << "统计 JSON 计划读取分配失败" << '\n';

        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }
    print_memory_statistics("serialization.plan_read_json.scratch", tracking.statistics(),
                            iterations);
  }

  {
    caors::tracking_resource result_tracking{&caors::memory::default_resource()};
    caors::tracking_resource temporary_tracking{&caors::memory::default_resource()};
    caors::memory::arena_resource temporary{64 * 1024, &temporary_tracking};
    serialization::execution_options options{.scratch_resource = &temporary,
                                             .result_resource = &result_tracking};
    for (std::size_t index = 0; index < iterations; ++index) {
      caors::memory::arena_scope scope{temporary};
      benchmark_actor target{};
      const auto status = serialization::messagepack::restore_into(
          fixture.plan, meta::make_any_ref(fixture.type, target), encoded.view(), options);
      if (status.failed()) {
        std::cerr << "统计 caors::serialization::messagepack::restore_into 分配失败\n";
        std::exit(EXIT_FAILURE);
      }
      consume(static_cast<std::uintptr_t>(target.id));
    }

    const caors::memory::arena_resource_statistics temporary_statistics = temporary.statistics();
    temporary.release();
    print_memory_statistics("serialization.plan_read_messagepack.result",
                            result_tracking.statistics(), iterations);
    print_memory_statistics("serialization.plan_read_messagepack.temporary_upstream",
                            temporary_tracking.statistics(), iterations);
    std::cout << "serialization.plan_read_messagepack.temporary_logical"
              << ": peak_bytes=" << temporary_statistics.peak_bytes_in_use
              << ", peak_chunks=" << temporary_statistics.peak_chunk_count
              << ", marks=" << temporary_statistics.mark_count
              << ", rewinds=" << temporary_statistics.rewind_count << '\n';
  }
}

} // namespace caors::benchmarks
