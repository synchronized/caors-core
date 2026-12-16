// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include <ctrack.hpp>

#include <array>
#include <cstdlib>
#include <iostream>

namespace caors::benchmarks {

void benchmark_method_calls(const caors::meta::registry& registry, std::size_t iterations) {
  benchmark_actor actor{7, 95.5F, true, "Ada"};
  const caors::meta::type type = registry.find_type<benchmark_actor>();
  const auto instance = caors::meta::make_any_ref(type, actor);
  const caors::meta::method sum_method = type.find_overloads("sum").single();
  const caors::meta::method assign_method = type.find_overloads("assign").single();
  const caors::meta::overload_set select_methods = type.find_overloads("select");
  const caors::meta::overload_set default_methods = type.find_overloads("add_default");
  const caors::meta::overload_set conversion_methods = type.find_overloads("take_i64");
  if (!sum_method || !assign_method || !select_methods || !default_methods || !conversion_methods) {
    std::cerr << "benchmark 方法未注册\n";
    std::exit(EXIT_FAILURE);
  }

  int left = 3;
  int right = 5;
  const std::array<caors::argument, 2> argument_refs{
      caors::arg(caors::meta::make_any_ref(caors::meta::resolve<decltype(left)>(registry), left)),
      caors::arg(
          caors::meta::make_any_ref(caors::meta::resolve<decltype(right)>(registry), right))};
  int unary = 3;
  const std::array<caors::argument, 1> unary_arguments{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(unary)>(registry), unary))};
  caors::meta::argument_match_options default_options{};
  default_options.allow_default_arguments = true;
  caors::meta::argument_match_options conversion_options{};
  conversion_options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;

  {
    CTRACK_NAME("meta.method.direct_call");
    for (std::size_t index = 0; index < iterations; ++index) {
      consume(static_cast<std::uintptr_t>(actor.sum(left, right)));
    }
  }

  {
    CTRACK_NAME("meta.method.member_non_const_invoke_result");
    for (std::size_t index = 0; index < iterations; ++index) {
      unary = static_cast<int>(index);
      const caors::meta::invoke_result result = assign_method.invoke(instance, unary_arguments);
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }

  {
    CTRACK_NAME("meta.method.overload_match_exact");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::method_match_result match = select_methods.match(unary_arguments);
      consume(static_cast<std::uintptr_t>(match.matched()));
    }
  }

  {
    CTRACK_NAME("meta.method.overload_invoke_exact");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::invoke_result result = select_methods.invoke(instance, unary_arguments);
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }

  {
    CTRACK_NAME("meta.method.default_match");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::method_match_result match =
          default_methods.match(unary_arguments, default_options);
      consume(static_cast<std::uintptr_t>(match.matched()));
    }
  }

  {
    CTRACK_NAME("meta.method.default_invoke");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::invoke_result result =
          default_methods.invoke(instance, unary_arguments, default_options);
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }

  {
    CTRACK_NAME("meta.method.numeric_conversion_match");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::method_match_result match =
          conversion_methods.match(unary_arguments, conversion_options);
      consume(static_cast<std::uintptr_t>(match.matched()));
    }
  }

  {
    CTRACK_NAME("meta.method.numeric_conversion_invoke");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::invoke_result result =
          conversion_methods.invoke(instance, unary_arguments, conversion_options);
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }

  {
    CTRACK_NAME("meta.method.invoke_any");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::invoke_result result = sum_method.invoke(instance, argument_refs);
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }

  {
    CTRACK_NAME("meta.method.lookup_invoke");
    for (std::size_t index = 0; index < iterations; ++index) {
      const caors::meta::invoke_result result =
          instance.get_type().find_overloads("sum").invoke(instance, argument_refs);
      consume(static_cast<std::uintptr_t>(*result.try_cast<const int>()));
    }
  }

  {
    CTRACK_NAME("meta.method.lookup_pack_arguments");
    for (std::size_t index = 0; index < iterations; ++index) {
      const auto result = instance.get_type().find_overloads("sum").invoke(
          instance, std::array{caors::arg(caors::meta::make_any_ref(
                                   caors::meta::resolve<decltype(left)>(registry), left)),
                               caors::arg(caors::meta::make_any_ref(
                                   caors::meta::resolve<decltype(right)>(registry), right))});
      const int* value = result.try_cast<const int>();
      consume(static_cast<std::uintptr_t>(value == nullptr ? 0 : *value));
    }
  }
}

} // namespace caors::benchmarks
