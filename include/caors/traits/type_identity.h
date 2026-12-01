// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_TRAITS_TYPE_IDENTITY_H_
#define CAORS_TRAITS_TYPE_IDENTITY_H_

#include "caors/core/type_guid.h"
#include "caors/traits/type_name.h"

#include <string_view>
#include <type_traits>

namespace caors::traits {

/**
 * @brief C++ 类型的静态名称和稳定 GUID 定制点。
 *
 * 默认名称复用 `type_name<T>`，默认 GUID 为空。模块可以对第二模板参数做受约束偏特化，
 * 用户类型也可以直接特化本 traits，以非空 constexpr shared_key 声明显式共享身份，
 * 用可选 uint32_t abi_revision 标明布局协议修订。
 */
template <typename T, typename = void> struct type_identity {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  [[nodiscard]] static std::string_view name() noexcept {
    if constexpr (has_type_name_v<type>) {
      return type_name<type>::value;
    } else {
      return {};
    }
  }

  [[nodiscard]] static constexpr core::type_guid guid() noexcept { return core::type_guid::nil(); }
};

/** @brief 查询可选的反射显示名，允许特化只声明共享键。 */
template <typename T> [[nodiscard]] std::string_view declared_type_name() {
  if constexpr (requires { type_identity<T>::name(); })
    return type_identity<T>::name();
  else if constexpr (has_type_name_v<T>)
    return type_name<T>::value;
  else
    return {};
}

/** @brief 查询可选稳定 GUID，未指定时返回空值。 */
template <typename T> [[nodiscard]] core::type_guid declared_type_guid() {
  if constexpr (requires { type_identity<T>::guid(); })
    return type_identity<T>::guid();
  else
    return {};
}

} // namespace caors::traits

#endif
