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
struct callable_signature<Return (Class::*)(Parameters...)> {
  using class_type = Class;
  using type = function_signature<Return, Parameters...>;
};

// 注册处只需宿主类型与调用签名；成员函数自身保留 const 和 noexcept 限定。
template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) const>
    : callable_signature<Return (Class::*)(Parameters...)> {};

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) noexcept>
    : callable_signature<Return (Class::*)(Parameters...)> {};

template <typename Class, typename Return, typename... Parameters>
struct callable_signature<Return (Class::*)(Parameters...) const noexcept>
    : callable_signature<Return (Class::*)(Parameters...)> {};

template <typename Callable>
using callable_signature_t =
    typename callable_signature<decltype(&std::decay_t<Callable>::operator())>::type;

} // namespace caors::meta::detail
