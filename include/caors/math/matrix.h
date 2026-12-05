// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <type_traits>

namespace caors {
/** @brief 使用列向量的 GLM 紧凑方阵，按 [列][行] 访问。 */
using glm::dmat2;
using glm::dmat3;
using glm::dmat4;
using glm::mat2;
using glm::mat3;
using glm::mat4;
} // namespace caors

namespace caors::math {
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

/** @brief 尝试求 4x4 矩阵逆矩阵；奇异矩阵返回 `false`。 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool try_inverse(const mat4_t<T>& matrix, mat4_t<T>& output,
                                         T epsilon = static_cast<T>(0.000001)) noexcept {
  T augmented[4][8]{};

  for (glm::length_t row = 0; row < 4; ++row) {
    for (glm::length_t column = 0; column < 4; ++column) {
      augmented[row][column] = matrix[column][row];
    }
    augmented[row][row + 4] = T{1};
  }

  for (glm::length_t column = 0; column < 4; ++column) {
    glm::length_t pivot_row = column;
    T pivot_abs = abs(augmented[column][column]);
    for (glm::length_t row = column + 1; row < 4; ++row) {
      const T candidate_abs = abs(augmented[row][column]);
      if (candidate_abs > pivot_abs) {
        pivot_abs = candidate_abs;
        pivot_row = row;
      }
    }

    if (pivot_abs <= epsilon) {
      output = mat4_t<T>{0};
      return false;
    }

    if (pivot_row != column) {
      for (glm::length_t index = 0; index < 8; ++index) {
        const T temporary = augmented[column][index];
        augmented[column][index] = augmented[pivot_row][index];
        augmented[pivot_row][index] = temporary;
      }
    }

    const T pivot = augmented[column][column];
    for (glm::length_t index = 0; index < 8; ++index) {
      augmented[column][index] /= pivot;
    }

    for (glm::length_t row = 0; row < 4; ++row) {
      if (row == column) {
        continue;
      }

      const T factor = augmented[row][column];
      for (glm::length_t index = 0; index < 8; ++index) {
        augmented[row][index] -= factor * augmented[column][index];
      }
    }
  }

  for (glm::length_t row = 0; row < 4; ++row) {
    for (glm::length_t column = 0; column < 4; ++column) {
      output[column][row] = augmented[row][column + 4];
    }
  }

  return true;
}

template <glm::length_t N, typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(const glm::mat<N, N, T>& lhs,
                                          const glm::mat<N, N, U>& rhs, E epsilon) noexcept {
  for (glm::length_t column = 0; column < N; ++column)
    if (!nearly_equal(lhs[column], rhs[column], epsilon))
      return false;
  return true;
}

template <glm::length_t N, typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(const glm::mat<N, N, T>& lhs,
                                          const glm::mat<N, N, U>& rhs) noexcept {
  return nearly_equal(lhs, rhs, static_cast<common_scalar_t<T, U>>(0.00001));
}

} // namespace caors::math
