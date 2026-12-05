// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

namespace caors::math {

/** @brief 由三个顶点定义的双面三角形，允许共线或重合的顶点。 */
template <typename T> struct triangle_t {
  using value_type = T;

  vec3_t<T> a{0};
  vec3_t<T> b{0};
  vec3_t<T> c{0};

  [[nodiscard]] constexpr bool operator==(const triangle_t&) const noexcept = default;
};

using triangle = triangle_t<float>;
using dtriangle = triangle_t<double>;

} // namespace caors::math
