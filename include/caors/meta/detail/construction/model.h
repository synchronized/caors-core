// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/detail/exact_argument.h"
#include "caors/meta/detail/construction/data.h"
#include "caors/meta/value/detail/any_construction.h"
#include <array>

namespace caors::meta::detail {

// registry_builder 的构造器与工厂只登记输入形参。
template <typename A>
concept construction_input_parameter =
    !std::is_volatile_v<std::remove_reference_t<A>> &&
    (!std::is_lvalue_reference_v<A> || std::is_const_v<std::remove_reference_t<A>>) &&
    (!std::is_rvalue_reference_v<A> || !std::is_const_v<std::remove_reference_t<A>>);

template <typename T>
construction_data
construction_data::make_resource_factory(caors::memory::memory_resource& record_resource,
                                         construction::resource_factory_fn create,
                                         construction::resource_destroy_fn destroy) {
  construction_data signature{
      type_id_of<T>(), {}, nullptr, construction_source::factory, record_resource};
  signature.resource_factory_ = create;
  signature.destroy_ = destroy;
  return signature;
}

template <typename T, typename... A, typename Call>
construction_data construction_data::describe(caors::memory::memory_resource& resource, Call call,
                                              construction_source source) {
  static_assert(std::is_nothrow_destructible_v<T>);
  static const std::array<parameter_descriptor, sizeof...(A)> parameters{
      {{type_id_of<std::remove_cvref_t<A>>(), detail::parameter_mode_of<A>()}...}};
  construction_data signature{type_id_of<T>(), parameters, call, source, resource};
  signature.invoke_borrowed_ = call;
  signature.matches_ = [](std::span<const argument> args) {
    [[maybe_unused]] std::size_t index = 0;
    return args.size() == sizeof...(A) && (detail::argument_matches<A>(args[index++]) && ...);
  };
  return signature;
}

template <typename T, typename... A>
construction_data construction_data::make(caors::memory::memory_resource& record_resource) {
  static_assert((detail::construction_input_parameter<A> && ...));
  return make_constructor<T, A...>(record_resource);
}

template <typename T, typename... A>
construction_data
construction_data::make_constructor(caors::memory::memory_resource& record_resource) {
  return describe<T, A...>(
      record_resource,
      [](meta::type type, auto args, caors::memory::memory_resource* resource) -> result<any> {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
          return any::emplace<T>(std::move(type), resource,
                                 detail::argument_value<A>(args[I])...);
        }(std::index_sequence_for<A...>{});
      });
}

template <typename T, auto Factory, typename R, typename... A>
construction_data construction_data::make_factory(caors::memory::memory_resource& record_resource,
                                                  R (*)(A...)) {
  static_assert(Factory != nullptr);
  static_assert((detail::construction_input_parameter<A> && ...));

  return describe<T, A...>(
      record_resource,
      [](meta::type type, auto args, caors::memory::memory_resource* resource) -> result<any> {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
          return detail::any_construction::from_factory<T>(std::move(type), resource, [&]() -> R {
            return Factory(detail::argument_value<A>(args[I])...);
          });
        }(std::index_sequence_for<A...>{});
      },
      construction_source::factory);
}

} // namespace caors::meta::detail
