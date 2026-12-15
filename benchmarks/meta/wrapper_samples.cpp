// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include "caors/meta/detail/method_record.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type/descriptor_model.h"
#include "caors/meta/property_accessor.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace caors::benchmarks {
namespace {

constexpr std::size_t registration_sample_count = 32;

template <std::size_t Index> struct property_registration_sample {
  int member = 0;
  int accessor = 0;

  [[nodiscard]] int get_accessor() const noexcept { return accessor; }
  void set_accessor(int value) noexcept { accessor = value; }
  [[nodiscard]] int get_readonly() const noexcept { return member; }
};

template <std::size_t Index> struct method_registration_sample {
  int value = 0;

  [[nodiscard]] int add(int argument) noexcept { return value + argument; }
  [[nodiscard]] int add(int left, int right) const noexcept { return value + left + right; }
  void reset() noexcept { value = 0; }
};

[[nodiscard]] std::string_view make_type_name(std::span<char> buffer, std::string_view prefix,
                                              std::size_t index) {
  if (buffer.size() <= prefix.size()) {
    return {};
  }

  std::copy(prefix.begin(), prefix.end(), buffer.begin());
  const std::to_chars_result result =
      std::to_chars(buffer.data() + prefix.size(), buffer.data() + buffer.size(), index);
  return result.ec == std::errc{}
             ? std::string_view{buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data())}
             : std::string_view{};
}

template <typename T> void warm_registration_type(std::string_view name) {
  (void)meta::detail::type_descriptor_of<T>();
  (void)string_name{name};
}

template <std::size_t... Index>
void warm_property_registration_types(std::index_sequence<Index...>) {
  std::array<char, 64> name{};
  (warm_registration_type<property_registration_sample<Index>>(
       make_type_name(name, "caors.benchmark.wrapper.property.", Index)),
   ...);
}

template <std::size_t... Index> void warm_method_registration_types(std::index_sequence<Index...>) {
  std::array<char, 64> name{};
  (warm_registration_type<method_registration_sample<Index>>(
       make_type_name(name, "caors.benchmark.wrapper.method.", Index)),
   ...);
}

template <std::size_t Index>
[[nodiscard]] error register_property_sample(meta::registry_builder& registry) {
  using sample_type = property_registration_sample<Index>;
  std::array<char, 64> name{};
  const std::string_view type_name =
      make_type_name(name, "caors.benchmark.wrapper.property.", Index);
  return registry.type<sample_type>(type_name)
      .template property<&sample_type::member>("member")
      .template property<&sample_type::get_accessor, &sample_type::set_accessor>("accessor")
      .template property<&sample_type::get_readonly>("readonly")
      .commit();
}

template <std::size_t Index>
[[nodiscard]] error register_method_sample(meta::registry_builder& registry) {
  using sample_type = method_registration_sample<Index>;
  using unary_method = int (sample_type::*)(int) noexcept;
  using binary_const_method = int (sample_type::*)(int, int) const noexcept;
  std::array<char, 64> name{};
  const std::string_view type_name = make_type_name(name, "caors.benchmark.wrapper.method.", Index);
  return registry.type<sample_type>(type_name)
      .template method<static_cast<unary_method>(&sample_type::add)>("add")
      .template method<static_cast<binary_const_method>(&sample_type::add)>("add")
      .template method<&sample_type::reset>("reset")
      .commit();
}

template <std::size_t... Index>
[[nodiscard]] error register_property_samples(meta::registry_builder& registry,
                                              std::index_sequence<Index...>) {
  error status{};
  ((status = status.failed() ? status : register_property_sample<Index>(registry)), ...);
  return status;
}

template <std::size_t... Index>
[[nodiscard]] error register_method_samples(meta::registry_builder& registry,
                                            std::index_sequence<Index...>) {
  error status{};
  ((status = status.failed() ? status : register_method_sample<Index>(registry)), ...);
  return status;
}

template <typename Register>
[[nodiscard]] memory_statistics measure_registration_allocations(Register&& register_samples) {
  tracking_resource tracking{&caors::default_resource()};
  {
    meta::registry_builder registry{meta::registry_options{.internal_resource = &tracking}};
    const error status = std::forward<Register>(register_samples)(registry);
    if (status.failed()) {
      std::cerr << "统计 meta wrapper 注册分配失败，错误码: " << status.value() << '\n';
      std::exit(EXIT_FAILURE);
    }
  }

  const memory_statistics result = tracking.statistics();
  if (result.bytes_in_use != 0) {
    std::cerr << "统计 meta wrapper 注册分配后仍有存活内存: " << result.bytes_in_use << '\n';
    std::exit(EXIT_FAILURE);
  }
  return result;
}

void print_layout(std::string_view name, std::size_t size, std::size_t alignment) {
  std::cout << name << ": size=" << size << ", alignment=" << alignment << '\n';
}

void print_registration_statistics(std::string_view name, const memory_statistics& statistics,
                                   const memory_statistics& baseline, std::size_t record_count,
                                   std::size_t node_count) {
  const auto allocation_count = statistics.allocation_count >= baseline.allocation_count
                                    ? statistics.allocation_count - baseline.allocation_count
                                    : 0;
  const auto bytes_allocated = statistics.bytes_allocated >= baseline.bytes_allocated
                                   ? statistics.bytes_allocated - baseline.bytes_allocated
                                   : 0;
  const double allocations_per_record =
      static_cast<double>(allocation_count) / static_cast<double>(record_count);
  const double bytes_per_record =
      static_cast<double>(bytes_allocated) / static_cast<double>(record_count);
  const double allocations_per_node =
      static_cast<double>(allocation_count) / static_cast<double>(node_count);
  const double bytes_per_node =
      static_cast<double>(bytes_allocated) / static_cast<double>(node_count);

  std::cout << name << ": records=" << record_count << ", nodes=" << node_count
            << ", net_allocations=" << allocation_count << " (" << allocations_per_record
            << "/record, " << allocations_per_node << "/node), net_bytes=" << bytes_allocated
            << " (" << bytes_per_record << "/record, " << bytes_per_node
            << "/node), gross_peak=" << statistics.peak_bytes_in_use
            << ", live=" << statistics.bytes_in_use << '\n';
}

} // namespace

void print_meta_wrapper_layout_samples() {
  std::cout << "\nMeta wrapper layout samples\n";
  print_layout("meta.detail.property_ops", sizeof(meta::detail::property_ops),
               alignof(meta::detail::property_ops));
  print_layout("meta.detail.property_record", sizeof(meta::detail::property_record),
               alignof(meta::detail::property_record));
  print_layout("meta.detail.method_ops", sizeof(meta::detail::method_ops),
               alignof(meta::detail::method_ops));
  print_layout("meta.detail.method_signature", sizeof(meta::detail::method_signature),
               alignof(meta::detail::method_signature));
  print_layout("meta.detail.method_record", sizeof(meta::detail::method_record),
               alignof(meta::detail::method_record));
  print_layout("meta.property", sizeof(meta::property), alignof(meta::property));
  print_layout("meta.method", sizeof(meta::method), alignof(meta::method));
  print_layout("meta.property_accessor", sizeof(meta::property_accessor),
               alignof(meta::property_accessor));
}

void print_meta_wrapper_registration_samples() {
  std::cout << "\nMeta wrapper registration allocation samples\n";

  (void)string_name{"member"};
  (void)string_name{"accessor"};
  (void)string_name{"readonly"};
  (void)string_name{"add"};
  (void)string_name{"reset"};
  warm_property_registration_types(std::make_index_sequence<registration_sample_count>{});
  warm_method_registration_types(std::make_index_sequence<registration_sample_count>{});

  const memory_statistics empty =
      measure_registration_allocations([](meta::registry_builder&) { return error{}; });
  const memory_statistics properties =
      measure_registration_allocations([](meta::registry_builder& registry) {
        return register_property_samples(registry,
                                         std::make_index_sequence<registration_sample_count>{});
      });
  const memory_statistics methods =
      measure_registration_allocations([](meta::registry_builder& registry) {
        return register_method_samples(registry,
                                       std::make_index_sequence<registration_sample_count>{});
      });

  std::cout << "meta.registration.empty_registry"
            << ": allocations=" << empty.allocation_count << ", bytes=" << empty.bytes_allocated
            << ", peak=" << empty.peak_bytes_in_use << ", live=" << empty.bytes_in_use << '\n';
  print_registration_statistics("meta.registration.property_mixed", properties, empty,
                                registration_sample_count, registration_sample_count * 3);
  print_registration_statistics("meta.registration.method_mixed", methods, empty,
                                registration_sample_count, registration_sample_count * 3);
}

} // namespace caors::benchmarks
