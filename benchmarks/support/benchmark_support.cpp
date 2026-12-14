// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include "caors/meta/registry_builder.h"
#include "caors/meta/registration.h"

#include <array>

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <system_error>

namespace caors::benchmarks {

std::size_t parse_iterations(int argc, char** argv) {
  constexpr std::size_t default_iterations = 100'000;
  if (argc <= 1) {
    return default_iterations;
  }

  std::string_view argument = argv[1];
  if (argument == "-h" || argument == "--help") {
    std::cout << "用法: caors_benchmarks [iterations]\n";
    std::cout << "默认 iterations = " << default_iterations << '\n';
    std::exit(EXIT_SUCCESS);
  }

  std::size_t iterations = default_iterations;
  const char* begin = argument.data();
  const char* end = begin + argument.size();
  const std::from_chars_result result = std::from_chars(begin, end, iterations);
  if (result.ec != std::errc{} || result.ptr != end || iterations == 0) {
    std::cerr << "无效 iterations 参数: " << argument << '\n';
    std::exit(EXIT_FAILURE);
  }

  return iterations;
}

namespace {
constexpr auto actor_guid = guid::literal("fa5216a8-5233-46ae-9277-1e6daebd4236");
}

const benchmark_actor_plan& frozen_actor_plan() {
  static const auto fixture = [] {
    meta::registry_builder types;
    if (auto status = types.type<benchmark_actor>(actor_guid, "caors.benchmark.actor")
                          .metadata(serialization::record{serialization::record_policy::all, 1})
                          .property<&benchmark_actor::id>("id")
                          .property<&benchmark_actor::health>("health")
                          .property<&benchmark_actor::active>("active")
                          .property<&benchmark_actor::name>("name")
                          .commit(); status.failed()) {
      std::cerr << "注册角色序列化基准类型失败" << '\n';
      std::exit(EXIT_FAILURE);
    }
    auto registry = types.build().value();
    auto type = registry.resolve<benchmark_actor>();
    serialization::plan_set_builder builder{registry};
    if (builder.add_root(type, serialization::plan_operation::capture |
                                   serialization::plan_operation::restore_into).failed()) {
      std::cerr << "登记角色序列化基准计划失败" << '\n';
      std::exit(EXIT_FAILURE);
    }
    auto plans = builder.build().value();
    return benchmark_actor_plan{type, plans, plans.find(type).value()};
  }();
  return fixture;
}

caors::value make_benchmark_actor_record(const benchmark_actor& actor) {
  using caors::value;
  const std::array<caors::record_field, 4> fields{{
      {"id", value{actor.id}},
      {"health", value{actor.health}},
      {"active", value{actor.active}},
      {"name", value::text(actor.name).value()},
  }};
  return value::record(actor_guid, fields).value();
}

caors::error write_benchmark_actor_json_direct(caors::serialization::writer& writer,
                                               const benchmark_actor& actor) {
  if (auto e = writer.begin_record({}, 4); e.failed())
    return e;
  if (auto e = writer.field("id"); e.failed())
    return e;
  if (auto e = writer.write_i64(actor.id); e.failed())
    return e;
  if (auto e = writer.field("health"); e.failed())
    return e;
  if (auto e = writer.write_f32(actor.health); e.failed())
    return e;
  if (auto e = writer.field("active"); e.failed())
    return e;
  if (auto e = writer.write_bool(actor.active); e.failed())
    return e;
  if (auto e = writer.field("name"); e.failed())
    return e;
  if (auto e = writer.write_string(actor.name); e.failed())
    return e;
  return writer.end_record();
}

void print_memory_statistics(std::string_view name, const caors::memory_statistics& statistics,
                             std::size_t iterations) {
  const double allocations_per_iteration =
      static_cast<double>(statistics.allocation_count) / static_cast<double>(iterations);
  const double bytes_per_iteration =
      static_cast<double>(statistics.bytes_allocated) / static_cast<double>(iterations);

  std::cout << name << ": allocations=" << statistics.allocation_count << " ("
            << allocations_per_iteration << "/iter), bytes=" << statistics.bytes_allocated << " ("
            << bytes_per_iteration << "/iter), peak=" << statistics.peak_bytes_in_use
            << ", live=" << statistics.bytes_in_use << '\n';
}

void ensure_benchmark_types_registered(caors::meta::registry& test_registry) {
  const caors::error registration_status =
      caors::meta::registration::type_<benchmark_actor>(test_registry, "caors.benchmark.actor")
          .property("id", &benchmark_actor::id)
          .property("health", &benchmark_actor::health)
          .property("active", &benchmark_actor::active)
          .property("name", &benchmark_actor::name)
          .property("health_int", &benchmark_actor::health_int, &benchmark_actor::set_health_int)
          .property("referenced_value", &benchmark_actor::referenced_value_ref,
                    &benchmark_actor::set_referenced_value)
          .property_readonly("readonly_id", &benchmark_actor::readonly_id)
          .method("sum", &benchmark_actor::sum)
          .method("assign", &benchmark_actor::assign)
          .method("select",
                  static_cast<int (benchmark_actor::*)(int) noexcept>(&benchmark_actor::select))
          .method("select", static_cast<int (benchmark_actor::*)(double) const noexcept>(
                                &benchmark_actor::select))
          .method("add_default", &benchmark_actor::add_default,
                  caors::meta::registration::default_argument(8))
          .method("take_i64", &benchmark_actor::take_i64)
          .commit();
  if (registration_status.failed()) {
    std::cerr << "注册 benchmark 类型失败\n";
    std::exit(EXIT_FAILURE);
  }
}

} // namespace caors::benchmarks
