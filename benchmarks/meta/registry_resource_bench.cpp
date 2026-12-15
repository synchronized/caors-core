// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/metadata.h"
#include "support/benchmark_support.h"

#include "caors/memory/arena_resource.h"
#include "caors/memory/size_class_pool.h"
#include "caors/memory/tracking.h"
#include "caors/meta/registration.h"

#include <ctrack.hpp>

#include <cstddef>
#include <iostream>
#include <optional>
#include <string>
#include <utility>

namespace caors::benchmarks {
namespace {

constexpr std::size_t registry_resource_type_count = 8;

template <std::size_t Index> struct registry_resource_type {
  int value = static_cast<int>(Index);
  [[nodiscard]] int get_value() const noexcept { return value; }
};

template <std::size_t Index>
[[nodiscard]] bool register_resource_type(meta::registry_builder& registry) {
  using value_type = registry_resource_type<Index>;
  const std::string name = "caors.benchmark.registry.resource." + std::to_string(Index);
  return registry.type<value_type>(name)
      .template property<&value_type::value>("value")(caors::serialization::field{})
      .template method<&value_type::get_value>("get_value")
      .metadata(caors::serialization::record{})
      .commit()
      .ok();
}

template <std::size_t... Indices>
[[nodiscard]] bool register_resource_types(meta::registry_builder& registry,
                                           std::index_sequence<Indices...>) {
  return (register_resource_type<Indices>(registry) && ...);
}

template <std::size_t... Indices>
void query_resource_types(const meta::registry& registry, std::size_t iterations,
                          std::index_sequence<Indices...>) {
  for (std::size_t iteration = 0; iteration < iterations; ++iteration) {
    ((consume(registry.find_type(type_id_of<registry_resource_type<Indices>>()).valid() ? 1U : 0U)),
     ...);
  }
}

[[nodiscard]] bool register_and_freeze(meta::registry_builder& registry,
                                       meta::registry_ref& owner) {
  if (!register_resource_types(registry, std::make_index_sequence<registry_resource_type_count>{}))
    return false;
  auto built = registry.build();
  if (!built)
    return false;
  owner = std::move(*built);
  return true;
}

void print_memory_sample(std::string_view strategy, std::string_view phase,
                         const memory_statistics& statistics) {
  std::cout << "meta.registry.resource strategy=" << strategy << " phase=" << phase
            << " allocations=" << statistics.allocation_count
            << " deallocations=" << statistics.deallocation_count
            << " bytes_allocated=" << statistics.bytes_allocated
            << " bytes_in_use=" << statistics.bytes_in_use
            << " peak_bytes=" << statistics.peak_bytes_in_use << '\n';
}

void benchmark_record_allocations() {
  tracking_resource tracking{&caors::default_resource()};
  {
    meta::registry_builder types{meta::registry_options{.internal_resource = &tracking}};
    auto sample = [&](std::string_view phase, auto operation) {
      const auto before = tracking.statistics();
      if (!operation()) {
        std::cerr << "登记记录采样失败 " << phase << '\n';
        return;
      }
      const auto after = tracking.statistics();
      std::cout << "meta.registry.record phase=" << phase
                << " allocations=" << after.allocation_count - before.allocation_count
                << " bytes_allocated=" << after.bytes_allocated - before.bytes_allocated
                << " bytes_in_use=" << after.bytes_in_use - before.bytes_in_use << '\n';
    };
    using item = registry_resource_type<0>;
    sample("discard", [&] { return types.type<item>("sample").validate().ok(); });
    sample("commit", [&] { return types.type<item>("sample").commit().ok(); });
    sample("duplicate", [&] {
      return types.type<item>("sample").commit() == meta::registration_errc::duplicate_id;
    });
  }
  print_memory_sample("record", "released", tracking.statistics());
}

void benchmark_system_resource(std::size_t iterations) {
  tracking_resource tracking{&caors::default_resource()};
  meta::registry_ref registry;
  meta::registry_builder types{meta::registry_options{.internal_resource = &tracking}};
  {
    CTRACK_NAME("meta.registry.resource.system.register");
    if (!register_and_freeze(types, registry)) {
      std::cerr << "system registry resource benchmark 注册失败\n";
      return;
    }
  }
  print_memory_sample("system", "live", tracking.statistics());
  {
    CTRACK_NAME("meta.registry.resource.system.query");
    query_resource_types(*registry, iterations,
                         std::make_index_sequence<registry_resource_type_count>{});
  }
  {
    CTRACK_NAME("meta.registry.resource.system.destroy");
    registry = {};
  }
  print_memory_sample("system", "released", tracking.statistics());
}

void benchmark_arena_resource(std::size_t iterations) {
  tracking_resource tracking{&caors::default_resource()};
  caors::arena_resource arena{4096, &tracking};
  meta::registry_ref registry;
  meta::registry_builder types{meta::registry_options{.internal_resource = &arena}};
  {
    CTRACK_NAME("meta.registry.resource.arena.register");
    if (!register_and_freeze(types, registry)) {
      std::cerr << "arena registry resource benchmark 注册失败\n";
      return;
    }
  }
  print_memory_sample("arena", "live", tracking.statistics());
  {
    CTRACK_NAME("meta.registry.resource.arena.query");
    query_resource_types(*registry, iterations,
                         std::make_index_sequence<registry_resource_type_count>{});
  }
  {
    CTRACK_NAME("meta.registry.resource.arena.destroy");
    registry = {};
  }
  print_memory_sample("arena", "destroyed", tracking.statistics());
  arena.release();
  print_memory_sample("arena", "released", tracking.statistics());
}

void benchmark_pool_resource(std::size_t iterations) {
  tracking_resource tracking{&caors::default_resource()};
  size_class_pool_resource pool{&tracking};
  meta::registry_ref registry;
  meta::registry_builder types{meta::registry_options{.internal_resource = &pool}};
  {
    CTRACK_NAME("meta.registry.resource.pool.register");
    if (!register_and_freeze(types, registry)) {
      std::cerr << "pool registry resource benchmark 注册失败\n";
      return;
    }
  }
  print_memory_sample("pool", "live", tracking.statistics());
  {
    CTRACK_NAME("meta.registry.resource.pool.query");
    query_resource_types(*registry, iterations,
                         std::make_index_sequence<registry_resource_type_count>{});
  }
  {
    CTRACK_NAME("meta.registry.resource.pool.destroy");
    registry = {};
  }
  print_memory_sample("pool", "destroyed", tracking.statistics());
  pool.release();
  print_memory_sample("pool", "released", tracking.statistics());
}

} // namespace

void benchmark_registry_resources(std::size_t iterations) {
  benchmark_record_allocations();
  benchmark_system_resource(iterations);
  benchmark_arena_resource(iterations);
  benchmark_pool_resource(iterations);
}

} // namespace caors::benchmarks
