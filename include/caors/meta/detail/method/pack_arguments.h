// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/argument.h"
#include "caors/meta/detail/type/resolve_native_type.h"

#include <array>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename T> argument native_argument(const registry* context, T&& value) {
  using U = std::remove_cvref_t<T>;
  if constexpr (std::is_same_v<U, argument>) {
    return value;
  } else if constexpr (std::is_same_v<U, any_ref> || std::is_same_v<U, const_any_ref>) {
    return arg(value);
  } else if constexpr (!std::is_lvalue_reference_v<T> &&
                       std::is_const_v<std::remove_reference_t<T>>) {
    return {};
  } else {
    auto ref = [&] {
      if constexpr (std::is_same_v<U, any>)
        return value.borrow();
      else
        return make_any_ref(resolve_native_type<U>(context), value);
    }();
    if constexpr (std::is_lvalue_reference_v<T>)
      return argument::from(ref);
    else
      return argument::move(ref);
  }
}

// 借用句柄本身可以是临时值，其指向的对象由调用方保活。
template <typename T>
inline constexpr bool stable_call_argument =
    std::is_lvalue_reference_v<T> || std::is_same_v<std::remove_cvref_t<T>, argument> ||
    std::is_same_v<std::remove_cvref_t<T>, any_ref> ||
    std::is_same_v<std::remove_cvref_t<T>, const_any_ref>;

template <typename... Args> struct native_arguments {
  explicit native_arguments([[maybe_unused]] const registry* context, Args&&... args)
      : values{native_argument(context, std::forward<Args>(args))...} {}
  std::array<argument, sizeof...(Args)> values;
  static constexpr bool allow_reference = (stable_call_argument<Args> && ...);
};

} // namespace caors::meta::detail
