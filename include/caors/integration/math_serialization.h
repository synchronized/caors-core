// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/integration/detail/math_types.h"
#include "caors/serialization/metadata.h"

namespace caors::integration {

/** @brief 在构建中的注册代一次登记数学反射字段与版本 1 存档记录。
 * 由调用模块登记原生类型。首次错误后应舍弃该构建器。
 */
[[nodiscard]] CAORS_LOCAL inline error register_math_records(meta::registry_builder& builder) {
  using namespace math;
  const auto annotate = [](auto& type) {
    type.metadata(serialization::record{serialization::record_policy::all, 1});
  };
  if (auto status = detail::add_float_math_types(builder, annotate); status.failed())
    return status;
  return detail::add_math_types<
      dvec2, dvec3, dvec4, dquat, dmat2, dmat3, dmat4, drect, daabb, dtriangle, dray, dsphere,
      dplane, dfrustum, ivec2, ivec3, ivec4, irect, iaabb, uvec2, uvec3, uvec4>(builder, annotate);
}

} // namespace caors::integration
