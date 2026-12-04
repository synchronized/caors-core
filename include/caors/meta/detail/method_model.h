// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_METHOD_MODEL_H_
#define CAORS_META_DETAIL_METHOD_MODEL_H_

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/detail/argument_access.h"
#include "caors/meta/detail/callable_signature.h"
#include "caors/meta/detail/constructor_access.h"
#include "caors/meta/detail/method_record.h"

namespace caors::meta::detail {

template <typename T> using method_value_type = argument_value_type<T>;

template <typename Return, typename Call>
[[nodiscard]] invoke_result invoke_native(const meta::type& owner, Call&& call) {
  static_assert(!std::is_rvalue_reference_v<Return>, "Reflection cannot borrow an rvalue return");
  if constexpr (std::is_void_v<Return>) {
    call();
    return invoke_result::void_value();
  } else {
    using T = std::remove_cvref_t<Return>;
    auto type = owner ? cap::detail::related_type<T>(owner) : meta::resolve<T>();
    if constexpr (std::is_lvalue_reference_v<Return>) {
      // 返回借用也随声明方法的插件层失效，即便字段本身是内建类型。
      if (const auto& layer = type_access::layer_of(owner); layer && !type_access::layer_of(type))
        type = type_access::make(type_access::registry_of(type), type_access::data_of(type), layer);
      auto& returned = call();
      return invoke_result::reference(any_ref::from(type, std::addressof(returned)));
    } else if constexpr (std::is_trivially_copyable_v<T> && std::is_copy_constructible_v<T>) {
      auto returned = call();
      return invoke_result::value(any::copy_from_raw(type, &returned));
    } else {
      return invoke_result::value(constructor_access::generate<T>(std::move(type), nullptr, call));
    }
  }
}

template <typename Class, typename Return, typename... Arguments, std::size_t... Index>
[[nodiscard]] invoke_result
invoke_member_impl(const meta::type& owner, Return (Class::*member)(Arguments...), Class& object,
                   std::span<const argument> arguments, std::index_sequence<Index...>) {
  return invoke_native<Return>(owner, [&]() -> decltype(auto) {
    return std::invoke(member, object, argument_value<Arguments>(arguments[Index])...);
  });
}

template <typename Class, typename Return, typename... Arguments, std::size_t... Index>
[[nodiscard]] invoke_result
invoke_member_impl(const meta::type& owner, Return (Class::*member)(Arguments...) const,
                   const Class& object, std::span<const argument> arguments,
                   std::index_sequence<Index...>) {
  return invoke_native<Return>(owner, [&]() -> decltype(auto) {
    return std::invoke(member, object, argument_value<Arguments>(arguments[Index])...);
  });
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] invoke_result
invoke_member_method(const method_record& method, const meta::type& owner, const void* object,
                     bool mutable_object, std::span<const argument> arguments) {
  if (object == nullptr || !mutable_object || !arguments_match<Arguments...>(arguments)) {
    return invoke_result::failed();
  }

  auto member = method.template load_member_pointer<Return (Class::*)(Arguments...)>();
  auto* instance = const_cast<Class*>(static_cast<const Class*>(object));
  return invoke_member_impl(owner, member, *instance, arguments,
                            std::index_sequence_for<Arguments...>{});
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] invoke_result
invoke_const_member_method(const method_record& method, const meta::type& owner, const void* object,
                           bool /*mutable_object*/, std::span<const argument> arguments) {
  if (object == nullptr || !arguments_match<Arguments...>(arguments)) {
    return invoke_result::failed();
  }

  auto member = method.template load_member_pointer<Return (Class::*)(Arguments...) const>();
  const auto* instance = static_cast<const Class*>(object);
  return invoke_member_impl(owner, member, *instance, arguments,
                            std::index_sequence_for<Arguments...>{});
}

template <typename Return>
[[nodiscard]] meta::type method_return_type(const method_record&) noexcept {
  if constexpr (std::is_void_v<method_value_type<Return>>) {
    return {};
  } else {
    return meta::resolve<method_value_type<Return>>();
  }
}

template <typename... Arguments>
[[nodiscard]] std::optional<meta::type> method_parameter_type(const method_record&,
                                                              std::size_t index) noexcept {
  if constexpr (sizeof...(Arguments) == 0) {
    return std::nullopt;
  } else {
    if (index >= sizeof...(Arguments)) {
      return std::nullopt;
    }

    std::array<meta::type, sizeof...(Arguments)> types{
        meta::resolve<method_value_type<Arguments>>()...};
    if (!types[index]) {
      return std::nullopt;
    }

    return types[index];
  }
}

template <typename... Arguments>
[[nodiscard]] argument_match_rank method_arguments_rank(const method_record&,
                                                        std::span<const argument> arguments,
                                                        argument_match_options options) noexcept {
  return arguments_rank<Arguments...>(arguments, options);
}

template <typename Owner, typename Return, auto Invoke, typename... Arguments>
bool method_model_dispatch(void*, method_request_kind kind, request_payload payload) {
  switch (kind) {
  case method_request_kind::owner_type: {
    auto& request = payload.get<method_type_request>();
    if constexpr (std::is_void_v<Owner>) {
      request.result = {};
    } else {
      request.result = meta::resolve<Owner>();
    }
    return true;
  }
  case method_request_kind::return_type: {
    auto& request = payload.get<method_type_request>();
    request.result = method_return_type<Return>(*request.method);
    return true;
  }
  case method_request_kind::parameter_count: {
    auto& request = payload.get<method_parameter_count_request>();
    request.result = sizeof...(Arguments);
    return true;
  }
  case method_request_kind::parameter_type: {
    auto& request = payload.get<method_parameter_type_request>();
    request.result = method_parameter_type<Arguments...>(*request.method, request.index);
    return true;
  }
  case method_request_kind::signature: {
    static const std::array<parameter_descriptor, sizeof...(Arguments)> parameters{
        {{runtime_type_of<Arguments>(), parameter_mode_of<Arguments>()}...}};
    payload.get<method_signature_request>().parameters = parameters;
    return true;
  }
  case method_request_kind::rank_arguments: {
    auto& request = payload.get<method_rank_arguments_request>();
    request.result =
        method_arguments_rank<Arguments...>(*request.method, request.arguments, request.options);
    return true;
  }
  case method_request_kind::prepare_arguments: {
    auto& request = payload.get<method_prepare_arguments_request>();
    request.result =
        prepare_arguments<Arguments...>(request.arguments, request.owners, request.options);
    return true;
  }
  case method_request_kind::invoke: {
    auto& request = payload.get<method_invoke_request>();
    if constexpr (std::is_reference_v<Return>) {
      if (request.has_temporaries) {
        request.result = invoke_result::failed(invoke_failure_reason::unsupported_return_value);
        return true;
      }
    }
    request.result = Invoke(*request.method, request.owner, request.object, request.mutable_object,
                            request.arguments);
    return true;
  }
  }
  return false;
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] method_wrapper::invoke_fn member_method_dispatch() noexcept {
  return &method_model_dispatch<Class, Return, &invoke_member_method<Class, Return, Arguments...>,
                                Arguments...>;
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] method_wrapper::invoke_fn const_member_method_dispatch() noexcept {
  return &method_model_dispatch<
      Class, Return, &invoke_const_member_method<Class, Return, Arguments...>, Arguments...>;
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] method_record make_method_record(std::string_view name,
                                               Return (Class::*member)(Arguments...),
                                               memory::memory_resource* resource = nullptr) {
  method_record method{
      string_name{name},
      member_method_dispatch<Class, Return, Arguments...>(),
      false,
      resource,
  };
  method.store_member_pointer(member);
  return method;
}

template <typename Class, typename Return, typename... Arguments>
[[nodiscard]] method_record make_method_record(std::string_view name,
                                               Return (Class::*member)(Arguments...) const,
                                               memory::memory_resource* resource = nullptr) {
  method_record method{
      string_name{name},
      const_member_method_dispatch<Class, Return, Arguments...>(),
      true,
      resource,
  };
  method.store_member_pointer(member);
  return method;
}

template <typename Return, typename... Arguments, std::size_t... Index>
[[nodiscard]] invoke_result
invoke_global_impl(const meta::type& owner, Return (*function)(Arguments...),
                   std::span<const argument> arguments, std::index_sequence<Index...>) {
  return invoke_native<Return>(owner, [&]() -> decltype(auto) {
    return std::invoke(function, argument_value<Arguments>(arguments[Index])...);
  });
}

template <typename Return, typename... Arguments>
[[nodiscard]] invoke_result invoke_global_method(const method_record& method,
                                                 const meta::type& owner, const void*, bool,
                                                 std::span<const argument> arguments) {
  if (!arguments_match<Arguments...>(arguments)) {
    return invoke_result::failed();
  }

  auto function = method.template load_member_pointer<Return (*)(Arguments...)>();
  if (function == nullptr) {
    return invoke_result::failed();
  }

  return invoke_global_impl(owner, function, arguments, std::index_sequence_for<Arguments...>{});
}

template <typename Callable, typename Return, typename... Arguments, std::size_t... Index>
[[nodiscard]] invoke_result
invoke_global_callable_impl(const meta::type& owner, const Callable& callable,
                            std::span<const argument> arguments, std::index_sequence<Index...>) {
  return invoke_native<Return>(owner, [&]() -> decltype(auto) {
    return std::invoke(callable, argument_value<Arguments>(arguments[Index])...);
  });
}

template <typename Callable, typename Return, typename... Arguments>
[[nodiscard]] invoke_result
invoke_global_callable_method(const method_record& method, const meta::type& owner, const void*,
                              bool, std::span<const argument> arguments) {
  if (!arguments_match<Arguments...>(arguments)) {
    return invoke_result::failed();
  }

  const auto* callable = method.template callable<Callable>();
  if (callable == nullptr) {
    return invoke_result::failed();
  }

  return invoke_global_callable_impl<Callable, Return, Arguments...>(
      owner, *callable, arguments, std::index_sequence_for<Arguments...>{});
}

template <typename Return, typename... Arguments>
[[nodiscard]] method_wrapper::invoke_fn global_method_dispatch() noexcept {
  return &method_model_dispatch<void, Return, &invoke_global_method<Return, Arguments...>,
                                Arguments...>;
}

template <typename Return, typename... Arguments>
[[nodiscard]] method_record make_global_method_record(std::string_view name,
                                                      Return (*function)(Arguments...)) {
  method_record method{
      string_name{name},
      global_method_dispatch<Return, Arguments...>(),
      true,
  };
  method.store_member_pointer(function);
  return method;
}

template <typename Callable, typename Signature> struct global_callable_method_factory;

template <typename Callable, typename Return, typename... Arguments>
struct global_callable_method_factory<Callable, function_signature<Return, Arguments...>> {
  [[nodiscard]] static method_wrapper::invoke_fn dispatch() noexcept {
    return &method_model_dispatch<
        void, Return, &invoke_global_callable_method<Callable, Return, Arguments...>, Arguments...>;
  }

  template <typename Value>
  [[nodiscard]] static method_record make(std::string_view name, Value&& callable) {
    method_record method{
        string_name{name},
        dispatch(),
        true,
    };
    method.store_callable(std::forward<Value>(callable));
    return method;
  }
};

template <typename Callable>
[[nodiscard]] method_record make_global_callable_method_record(std::string_view name,
                                                               Callable&& callable) {
  using value_type = std::decay_t<Callable>;
  using signature = callable_signature_t<value_type>;
  return global_callable_method_factory<value_type, signature>::make(
      name, std::forward<Callable>(callable));
}

} // namespace caors::meta::detail

#endif
