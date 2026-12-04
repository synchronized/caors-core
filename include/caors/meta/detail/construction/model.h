// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/detail/exact_argument.h"
#include "caors/meta/construction.h"
#include "caors/meta/detail/constructor_access.h"
#include <array>

namespace caors::meta {

namespace detail {

template <typename A>
concept native_parameter =
    !std::is_volatile_v<std::remove_reference_t<A>> &&
    (!std::is_lvalue_reference_v<A> || std::is_const_v<std::remove_reference_t<A>>) &&
    (!std::is_rvalue_reference_v<A> || !std::is_const_v<std::remove_reference_t<A>>);

template <typename A> decltype(auto) constructor_argument(any& candidate) {
  using U = std::remove_cvref_t<A>;
  if constexpr (std::is_lvalue_reference_v<A> && !std::is_const_v<std::remove_reference_t<A>>)
    return *candidate.try_cast<U>();
  else if constexpr (std::is_lvalue_reference_v<A> ||
                     (!std::is_reference_v<A> && !std::is_move_constructible_v<U>))
    return *candidate.try_cast<const U>();
  else
    return std::move(*candidate.try_cast<U>());
}

template <typename A> decltype(auto) constructor_argument(const argument& arg) {
  return argument_value<A>(arg);
}

} // namespace detail

template <typename T>
construction construction::make_resource_factory(memory_resource& record_resource,
                                                 resource_factory_fn create,
                                                 resource_destroy_fn destroy) {
  construction signature{
      type_id_of<T>(), {}, nullptr, construction_source::factory, record_resource};
  signature.resource_factory_ = create;
  signature.destroy_ = destroy;
  return signature;
}

template <typename T, typename... A, typename Call>
construction construction::describe(memory_resource& resource, Call call,
                                    construction_source source) {
  static_assert(std::is_nothrow_destructible_v<T>);
  static const std::array<parameter_descriptor, sizeof...(A)> parameters{
      {{type_id_of<std::remove_cvref_t<A>>(), detail::parameter_mode_of<A>()}...}};
  construction signature{type_id_of<T>(), parameters, call, source, resource};
  signature.invoke_borrowed_ = call;
  signature.matches_ = [](std::span<const argument> args) {
    [[maybe_unused]] std::size_t index = 0;
    return args.size() == sizeof...(A) && (detail::argument_matches<A>(args[index++]) && ...);
  };
  return signature;
}

template <typename T, typename... A>
construction construction::make(memory_resource& record_resource) {
  static_assert((detail::native_parameter<A> && ...));
  return make_constructor<T, A...>(record_resource);
}

template <typename T, typename... A>
construction construction::make_constructor(memory_resource& record_resource) {
  return describe<T, A...>(
      record_resource, [](meta::type type, auto args, memory_resource* resource) -> result<any> {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
          return detail::constructor_access::emplace<T>(
              std::move(type), resource, detail::constructor_argument<A>(args[I])...);
        }(std::index_sequence_for<A...>{});
      });
}

template <typename T, auto Factory, typename R, typename... A>
construction construction::make_factory(memory_resource& record_resource, R (*)(A...)) {
  static_assert(Factory != nullptr);
  static_assert((detail::native_parameter<A> && ...));

  return describe<T, A...>(
      record_resource,
      [](meta::type type, auto args, memory_resource* resource) -> result<any> {
        auto call = [&]<std::size_t... I>(std::index_sequence<I...>) -> R {
          return Factory(detail::constructor_argument<A>(args[I])...);
        };
        if constexpr (std::same_as<R, T>) {
          return detail::constructor_access::generate<T>(std::move(type), resource, [&]() -> T {
            return call(std::index_sequence_for<A...>{});
          });
        } else {
          static_assert(std::same_as<R, result<T, typename R::error_type>>);
          auto produced = call(std::index_sequence_for<A...>{});
          if (!produced)
            return unexpected{error{std::move(produced).error()}};
          if constexpr (std::is_move_constructible_v<T>)
            return detail::constructor_access::emplace<T>(std::move(type), resource,
                                                          std::move(*produced));
          else
            return detail::constructor_access::emplace<T>(std::move(type), resource,
                                                          std::as_const(*produced));
        }
      },
      construction_source::factory);
}

} // namespace caors::meta
