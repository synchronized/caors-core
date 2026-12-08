// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <type_traits>

namespace caors::meta::detail {

template <typename Return, typename... Parameters> struct function_signature {
  using return_type = Return;
};

template <typename Signature> struct callable_signature;

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) const> {
  using class_type = Class;
  using type = function_signature<Return, Parameters...>;
};

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) const noexcept> {
  using class_type = Class;
  using type = function_signature<Return, Parameters...>;
};

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...)> {
  using class_type = Class;
  using type = function_signature<Return, Parameters...>;
};

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) noexcept> {
  using class_type = Class;
  using type = function_signature<Return, Parameters...>;
};

template <typename Callable>
using callable_signature_t =
    typename callable_signature<decltype(&std::decay_t<Callable>::operator())>::type;

} // namespace caors::meta::detail
