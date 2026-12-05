// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/detail/callable_signature.h"
#include "caors/meta/call/detail/prepare_arguments.h"
#include "caors/meta/value/detail/any_construction.h"
#include "caors/meta/detail/method/record.h"

#include <array>
#include <functional>
#include <string_view>

namespace caors::meta::detail {

template <typename Return, typename Call>
[[nodiscard]] invoke_result invoke_native(const registry* context, Call&& call) {
  static_assert(!std::is_rvalue_reference_v<Return>, "Reflection cannot borrow an rvalue return");
  if constexpr (std::is_void_v<Return>) {
    call();
    return invoke_result::void_value();
  } else {
    using T = std::remove_cvref_t<Return>;
    auto type = resolve_native_type<T>(context);
    if constexpr (std::is_lvalue_reference_v<Return>) {
      auto& returned = call();
      return invoke_result::reference(meta::make_any_ref(type, returned));
    } else if constexpr (std::is_trivially_copyable_v<T> && std::is_copy_constructible_v<T>) {
      auto returned = call();
      return invoke_result::value(any::copy_from_raw(type, &returned));
    } else {
      return invoke_result::value(any_construction::generate<T>(std::move(type), nullptr, call));
    }
  }
}

template <typename Owner, bool IsConst, typename Callable, typename Return, typename... Args>
struct method_model {
  template <std::size_t... I>
  static invoke_result invoke_impl(const Callable& callable, const registry* context,
                                   const void* object, std::span<const argument> arguments,
                                   std::index_sequence<I...>) {
    return invoke_native<Return>(context, [&]() -> decltype(auto) {
      if constexpr (std::is_void_v<Owner>) {
        return std::invoke(callable, argument_value<Args>(arguments[I])...);
      } else if constexpr (IsConst) {
        return std::invoke(callable, *static_cast<const Owner*>(object),
                           argument_value<Args>(arguments[I])...);
      } else {
        auto* instance = const_cast<Owner*>(static_cast<const Owner*>(object));
        return std::invoke(callable, *instance, argument_value<Args>(arguments[I])...);
      }
    });
  }

  static invoke_result invoke(const void* state, const registry* context, const void* object,
                              std::span<const argument> arguments) {
    const auto& callable = *static_cast<const Callable*>(state);
    if constexpr (std::is_pointer_v<Callable> || std::is_member_pointer_v<Callable>) {
      if (callable == nullptr)
        return invoke_result::failed(invoke_failure_reason::invocation_failed);
    }
    auto result =
        invoke_impl(callable, context, object, arguments, std::index_sequence_for<Args...>{});
    if (!result && result.failure_reason() == invoke_failure_reason::none)
      return invoke_result::failed(invoke_failure_reason::invocation_failed);
    return result;
  }

  template <typename T> static constexpr method_signature::resolve_type resolver() noexcept {
    if constexpr (std::is_void_v<T>)
      return nullptr;
    else
      return &resolve_native_type<T>;
  }

  static constexpr invoke_result_kind return_kind() noexcept {
    if constexpr (std::is_void_v<Return>)
      return invoke_result_kind::void_value;
    else if constexpr (!std::is_reference_v<Return>)
      return invoke_result_kind::value;
    else if constexpr (std::is_const_v<std::remove_reference_t<Return>>)
      return invoke_result_kind::const_reference;
    else
      return invoke_result_kind::reference;
  }

  static const method_ops& operations() noexcept {
    static const std::array<parameter_descriptor, sizeof...(Args)> parameters{
        {{type_id_of<Args>(), parameter_mode_of<Args>()}...}};
    static constexpr std::array<method_signature::resolve_type, sizeof...(Args)> types{
        &resolve_native_type<Args>...};
    static const method_ops ops{
        {resolver<Owner>(), resolver<Return>(), return_kind(), IsConst, parameters, types},
        &arguments_rank<Args...>,
        &prepare_arguments<Args...>,
        &invoke};
    return ops;
  }
};

template <typename Class, typename Return, typename... Args>
[[nodiscard]] method_record make_method_record(std::string_view name,
                                               Return (Class::*member)(Args...),
                                               memory::memory_resource* resource = nullptr) {
  using model = method_model<Class, false, decltype(member), Return, Args...>;
  return {string_name{name}, model::operations(), member, resource};
}

template <typename Class, typename Return, typename... Args>
[[nodiscard]] method_record make_method_record(std::string_view name,
                                               Return (Class::*member)(Args...) const,
                                               memory::memory_resource* resource = nullptr) {
  using model = method_model<Class, true, decltype(member), Return, Args...>;
  return {string_name{name}, model::operations(), member, resource};
}

template <typename Return, typename... Args>
[[nodiscard]] method_record make_global_method_record(std::string_view name,
                                                      Return (*function)(Args...),
                                                      memory::memory_resource* resource) {
  using model = method_model<void, true, decltype(function), Return, Args...>;
  return {string_name{name}, model::operations(), function, resource};
}

template <typename Callable, typename Return, typename... Args>
[[nodiscard]] method_record make_callable_record(std::string_view name, Callable&& callable,
                                                 memory::memory_resource* resource,
                                                 function_signature<Return, Args...>) {
  using model = method_model<void, true, std::decay_t<Callable>, Return, Args...>;
  return {string_name{name}, model::operations(), std::forward<Callable>(callable), resource};
}

template <typename Callable>
[[nodiscard]] method_record make_global_callable_method_record(std::string_view name,
                                                               Callable&& callable,
                                                               memory::memory_resource* resource) {
  using signature = callable_signature_t<std::decay_t<Callable>>;
  return make_callable_record(name, std::forward<Callable>(callable), resource, signature{});
}

} // namespace caors::meta::detail
