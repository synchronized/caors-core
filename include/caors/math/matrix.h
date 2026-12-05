// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <limits>
#include <type_traits>

namespace caors::math {

namespace detail {
// C++20 的常量求值也需要拒绝 NaN 和无穷。
template <typename T> [[nodiscard]] constexpr bool finite_scalar(T value) noexcept {
  return value >= std::numeric_limits<T>::lowest() && value <= std::numeric_limits<T>::max();
}
} // namespace detail

/** @brief 求 4x4 逆矩阵。奇异、非有限输入或结果、无效容差均返回 false 并清零输出。 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool try_inverse(const mat4_t<T>& matrix, mat4_t<T>& output,
                                         T epsilon = static_cast<T>(0.000001)) noexcept {
  T augmented[4][8]{};
  if (!detail::finite_scalar(epsilon) || epsilon < 0) {
    output = mat4_t<T>{0};
    return false;
  }

  for (glm::length_t row = 0; row < 4; ++row) {
    for (glm::length_t column = 0; column < 4; ++column) {
      augmented[row][column] = matrix[column][row];
      if (!detail::finite_scalar(augmented[row][column])) {
        output = mat4_t<T>{0};
        return false;
      }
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

    if (!detail::finite_scalar(pivot_abs) || pivot_abs <= epsilon) {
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
      if (!detail::finite_scalar(output[column][row])) {
        output = mat4_t<T>{0};
        return false;
      }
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
