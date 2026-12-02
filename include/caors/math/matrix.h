// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <array>
#include <cstddef>
#include <type_traits>

namespace caors::math {

/** @brief 3x3 矩阵模板，按行主序存储。 */
template <typename T> struct mat3_t {
  using value_type = T;

  T values[9]{};

  /** @brief 按列号递增复制各列，分量顺序与行号一致。 */
  [[nodiscard]] constexpr std::array<vec3_t<T>, 3> columns() const noexcept {
    std::array<vec3_t<T>, 3> result{};
    for (std::size_t column = 0; column < result.size(); ++column)
      result[column] = {(*this)(0, column), (*this)(1, column), (*this)(2, column)};
    return result;
  }

  /** @brief 以完整的有序列向量替换矩阵内容。 */
  constexpr void set_columns(const std::array<vec3_t<T>, 3>& columns) noexcept {
    for (std::size_t column = 0; column < columns.size(); ++column) {
      (*this)(0, column) = columns[column].x;
      (*this)(1, column) = columns[column].y;
      (*this)(2, column) = columns[column].z;
    }
  }

  [[nodiscard]] static constexpr mat3_t zero() noexcept { return {}; }

  [[nodiscard]] static constexpr mat3_t identity() noexcept {
    mat3_t result{};
    result(0, 0) = T{1};
    result(1, 1) = T{1};
    result(2, 2) = T{1};
    return result;
  }

  [[nodiscard]] constexpr T& operator()(std::size_t row, std::size_t column) noexcept {
    return values[row * 3U + column];
  }

  [[nodiscard]] constexpr const T& operator()(std::size_t row, std::size_t column) const noexcept {
    return values[row * 3U + column];
  }
};

/** @brief 4x4 矩阵模板，按行主序存储。 */
template <typename T> struct mat4_t {
  using value_type = T;

  T values[16]{};

  /** @brief 按列号递增复制各列，分量顺序与行号一致。 */
  [[nodiscard]] constexpr std::array<vec4_t<T>, 4> columns() const noexcept {
    std::array<vec4_t<T>, 4> result{};
    for (std::size_t column = 0; column < result.size(); ++column)
      result[column] = {(*this)(0, column), (*this)(1, column), (*this)(2, column),
                        (*this)(3, column)};
    return result;
  }

  /** @brief 以完整的有序列向量替换矩阵内容。 */
  constexpr void set_columns(const std::array<vec4_t<T>, 4>& columns) noexcept {
    for (std::size_t column = 0; column < columns.size(); ++column) {
      (*this)(0, column) = columns[column].x;
      (*this)(1, column) = columns[column].y;
      (*this)(2, column) = columns[column].z;
      (*this)(3, column) = columns[column].w;
    }
  }

  [[nodiscard]] static constexpr mat4_t zero() noexcept { return {}; }

  [[nodiscard]] static constexpr mat4_t identity() noexcept {
    mat4_t result{};
    result(0, 0) = T{1};
    result(1, 1) = T{1};
    result(2, 2) = T{1};
    result(3, 3) = T{1};
    return result;
  }

  [[nodiscard]] constexpr T& operator()(std::size_t row, std::size_t column) noexcept {
    return values[row * 4U + column];
  }

  [[nodiscard]] constexpr const T& operator()(std::size_t row, std::size_t column) const noexcept {
    return values[row * 4U + column];
  }
};

using mat3f = mat3_t<float>;
using mat4f = mat4_t<float>;
using mat3 = mat3f;
using mat4 = mat4f;

using dmat3 = mat3_t<double>;
using dmat4 = mat4_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(const mat3_t<T>& lhs, const mat3_t<U>& rhs) noexcept {
  for (std::size_t index = 0; index < 9U; ++index) {
    if (lhs.values[index] != rhs.values[index]) {
      return false;
    }
  }
  return true;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(const mat4_t<T>& lhs, const mat4_t<U>& rhs) noexcept {
  for (std::size_t index = 0; index < 16U; ++index) {
    if (lhs.values[index] != rhs.values[index]) {
      return false;
    }
  }
  return true;
}

template <typename T, typename U>
[[nodiscard]] constexpr mat3_t<common_scalar_t<T, U>> operator*(const mat3_t<T>& lhs,
                                                                const mat3_t<U>& rhs) noexcept {
  mat3_t<common_scalar_t<T, U>> result{};
  for (std::size_t row = 0; row < 3U; ++row) {
    for (std::size_t column = 0; column < 3U; ++column) {
      for (std::size_t item = 0; item < 3U; ++item) {
        result(row, column) += lhs(row, item) * rhs(item, column);
      }
    }
  }
  return result;
}

template <typename T, typename U>
[[nodiscard]] constexpr mat4_t<common_scalar_t<T, U>> operator*(const mat4_t<T>& lhs,
                                                                const mat4_t<U>& rhs) noexcept {
  mat4_t<common_scalar_t<T, U>> result{};
  for (std::size_t row = 0; row < 4U; ++row) {
    for (std::size_t column = 0; column < 4U; ++column) {
      for (std::size_t item = 0; item < 4U; ++item) {
        result(row, column) += lhs(row, item) * rhs(item, column);
      }
    }
  }
  return result;
}

template <typename T, typename U>
[[nodiscard]] constexpr vec3_t<common_scalar_t<T, U>> operator*(const mat3_t<T>& matrix,
                                                                vec3_t<U> value) noexcept {
  return {
      matrix(0, 0) * value.x + matrix(0, 1) * value.y + matrix(0, 2) * value.z,
      matrix(1, 0) * value.x + matrix(1, 1) * value.y + matrix(1, 2) * value.z,
      matrix(2, 0) * value.x + matrix(2, 1) * value.y + matrix(2, 2) * value.z,
  };
}

template <typename T, typename U>
[[nodiscard]] constexpr vec4_t<common_scalar_t<T, U>> operator*(const mat4_t<T>& matrix,
                                                                vec4_t<U> value) noexcept {
  return {
      matrix(0, 0) * value.x + matrix(0, 1) * value.y + matrix(0, 2) * value.z +
          matrix(0, 3) * value.w,
      matrix(1, 0) * value.x + matrix(1, 1) * value.y + matrix(1, 2) * value.z +
          matrix(1, 3) * value.w,
      matrix(2, 0) * value.x + matrix(2, 1) * value.y + matrix(2, 2) * value.z +
          matrix(2, 3) * value.w,
      matrix(3, 0) * value.x + matrix(3, 1) * value.y + matrix(3, 2) * value.z +
          matrix(3, 3) * value.w,
  };
}

/** @brief 尝试求 4x4 矩阵逆矩阵；奇异矩阵返回 `false`。 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool try_inverse(const mat4_t<T>& matrix, mat4_t<T>& output,
                                         T epsilon = static_cast<T>(0.000001)) noexcept {
  T augmented[4][8]{};

  for (std::size_t row = 0; row < 4U; ++row) {
    for (std::size_t column = 0; column < 4U; ++column) {
      augmented[row][column] = matrix(row, column);
    }
    augmented[row][row + 4U] = T{1};
  }

  for (std::size_t column = 0; column < 4U; ++column) {
    std::size_t pivot_row = column;
    T pivot_abs = abs(augmented[column][column]);
    for (std::size_t row = column + 1U; row < 4U; ++row) {
      const T candidate_abs = abs(augmented[row][column]);
      if (candidate_abs > pivot_abs) {
        pivot_abs = candidate_abs;
        pivot_row = row;
      }
    }

    if (pivot_abs <= epsilon) {
      output = mat4_t<T>::zero();
      return false;
    }

    if (pivot_row != column) {
      for (std::size_t index = 0; index < 8U; ++index) {
        const T temporary = augmented[column][index];
        augmented[column][index] = augmented[pivot_row][index];
        augmented[pivot_row][index] = temporary;
      }
    }

    const T pivot = augmented[column][column];
    for (std::size_t index = 0; index < 8U; ++index) {
      augmented[column][index] /= pivot;
    }

    for (std::size_t row = 0; row < 4U; ++row) {
      if (row == column) {
        continue;
      }

      const T factor = augmented[row][column];
      for (std::size_t index = 0; index < 8U; ++index) {
        augmented[row][index] -= factor * augmented[column][index];
      }
    }
  }

  for (std::size_t row = 0; row < 4U; ++row) {
    for (std::size_t column = 0; column < 4U; ++column) {
      output(row, column) = augmented[row][column + 4U];
    }
  }

  return true;
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(const mat3_t<T>& lhs, const mat3_t<U>& rhs,
                                          E epsilon) noexcept {
  for (std::size_t index = 0; index < 9U; ++index) {
    if (!nearly_equal(lhs.values[index], rhs.values[index], epsilon)) {
      return false;
    }
  }
  return true;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(const mat3_t<T>& lhs, const mat3_t<U>& rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(const mat4_t<T>& lhs, const mat4_t<U>& rhs,
                                          E epsilon) noexcept {
  for (std::size_t index = 0; index < 16U; ++index) {
    if (!nearly_equal(lhs.values[index], rhs.values[index], epsilon)) {
      return false;
    }
  }
  return true;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(const mat4_t<T>& lhs, const mat4_t<U>& rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math
