// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/detail/scalar_identity.h"

#include <type_traits>

namespace caors::core {

/** @brief 原生类型的稳定 GUID。规范标量使用固定值；业务类型可特化 value，其余类型默认 nil。 */
template <typename T> struct type_guid_traits {
  static constexpr base::guid value = detail::scalar_identity_v<T>.guid;
};

/** @brief 读取忽略顶层 cv/ref 的声明 GUID。未声明时返回 nil。 */
template <typename T> [[nodiscard]] constexpr base::guid declared_type_guid() noexcept {
  return type_guid_traits<std::remove_cvref_t<T>>::value;
}

} // namespace caors::core
