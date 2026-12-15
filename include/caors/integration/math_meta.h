// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/integration/detail/math_types.h"

namespace caors::integration {

/** @brief 向正在构建的一代登记一个内建数学类型的固定 GUID 和可编辑属性。 */
template <typename T>
  requires requires(meta::registry_builder::type_registration<T>& draft) {
    detail::add_fields(draft);
    requires static_cast<bool>(declared_stable_type_id<T>());
    requires (!declared_type_name<T>().empty());
  }
[[nodiscard]] CAORS_LOCAL error register_math_type(meta::registry_builder& builder) {
  return detail::add_math_type<T>(builder, [](auto&) {});
}

/** @brief 登记单精度数学类型及 transform。每代调用一次，首个错误返回后应舍弃构建器。 */
[[nodiscard]] CAORS_LOCAL inline error register_math_types(meta::registry_builder& builder) {
  return detail::add_float_math_types(builder, [](auto&) {});
}

} // namespace caors::integration
