// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/config.h"

#include <glm/ext/quaternion_double.hpp>
#include <type_traits>

namespace caors {

/** @brief GLM 紧凑向量的公共类型名。 */
using glm::dvec2;
using glm::dvec3;
using glm::dvec4;
using glm::ivec2;
using glm::ivec3;
using glm::ivec4;
using glm::uvec2;
using glm::uvec3;
using glm::uvec4;
using glm::vec2;
using glm::vec3;
using glm::vec4;

/** @brief 使用列向量的 GLM 紧凑方阵，按 [列][行] 访问。 */
using glm::dmat2;
using glm::dmat3;
using glm::dmat4;
using glm::mat2;
using glm::mat3;
using glm::mat4;

/** @brief GLM 紧凑四元数，四标量构造顺序为 w、x、y、z。 */
using glm::dquat;
using glm::quat;

} // namespace caors

namespace caors::math {

template <typename... Types> using common_scalar_t = std::common_type_t<Types...>;

/** @brief 指定标量类型的二维、三维和四维紧凑向量。 */
template <typename T> using vec2_t = glm::vec<2, T, glm::defaultp>;
template <typename T> using vec3_t = glm::vec<3, T, glm::defaultp>;
template <typename T> using vec4_t = glm::vec<4, T, glm::defaultp>;

using caors::dvec2;
using caors::dvec3;
using caors::dvec4;
using caors::ivec2;
using caors::ivec3;
using caors::ivec4;
using caors::uvec2;
using caors::uvec3;
using caors::uvec4;
using caors::vec2;
using caors::vec3;
using caors::vec4;

using vec2f = vec2;
using vec3f = vec3;
using vec4f = vec4;

using caors::dmat2;
using caors::dmat3;
using caors::dmat4;
using caors::mat2;
using caors::mat3;
using caors::mat4;
template <typename T> using mat2_t = glm::mat<2, 2, T>;
template <typename T> using mat3_t = glm::mat<3, 3, T>;
template <typename T> using mat4_t = glm::mat<4, 4, T>;
using mat2f = mat2;
using mat3f = mat3;
using mat4f = mat4;

template <typename T> using quat_t = glm::qua<T, glm::defaultp>;
using caors::dquat;
using caors::quat;
using quatf = quat;

} // namespace caors::math
