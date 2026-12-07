// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"

#include <type_traits>

namespace caors::identity {

/** @brief 原生类型的稳定 GUID。业务类型可特化 value，默认值为 nil。 */
template <typename T> struct type_guid_traits {
  static constexpr identity::guid value{};
};

/** @brief 读取忽略顶层 cv/ref 的声明 GUID。未声明时返回 nil。 */
template <typename T> [[nodiscard]] constexpr identity::guid declared_type_guid() noexcept {
  return type_guid_traits<std::remove_cvref_t<T>>::value;
}

} // namespace caors::identity
