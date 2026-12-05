// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <type_traits>

namespace caors::math {

template <typename T, typename U>
  requires(std::is_arithmetic_v<T> && std::is_arithmetic_v<U>)
[[nodiscard]] constexpr common_scalar_t<T, U> min(T lhs, U rhs) noexcept {
  return lhs < rhs ? lhs : rhs;
}

template <glm::length_t L, glm::qualifier Q, typename T, typename U>
[[nodiscard]] constexpr auto min(const glm::vec<L, T, Q>& lhs,
                                 const glm::vec<L, U, Q>& rhs) noexcept {
  glm::vec<L, common_scalar_t<T, U>, Q> result{0};
  for (glm::length_t i = 0; i < L; ++i)
    result[i] = math::min(lhs[i], rhs[i]);
  return result;
}

template <typename T, typename U>
  requires(std::is_arithmetic_v<T> && std::is_arithmetic_v<U>)
[[nodiscard]] constexpr common_scalar_t<T, U> max(T lhs, U rhs) noexcept {
  return lhs > rhs ? lhs : rhs;
}

template <glm::length_t L, glm::qualifier Q, typename T, typename U>
[[nodiscard]] constexpr auto max(const glm::vec<L, T, Q>& lhs,
                                 const glm::vec<L, U, Q>& rhs) noexcept {
  glm::vec<L, common_scalar_t<T, U>, Q> result{0};
  for (glm::length_t i = 0; i < L; ++i)
    result[i] = math::max(lhs[i], rhs[i]);
  return result;
}

template <glm::length_t L, typename T, glm::qualifier Q>
  requires std::is_arithmetic_v<T>
[[nodiscard]] constexpr auto abs(const glm::vec<L, T, Q>& value) noexcept {
  glm::vec<L, T, Q> result{0};
  for (glm::length_t i = 0; i < L; ++i)
    result[i] = math::abs(value[i]);
  return result;
}

template <typename T, typename U, typename V>
  requires(std::is_arithmetic_v<T> && std::is_arithmetic_v<U> && std::is_arithmetic_v<V>)
[[nodiscard]] constexpr common_scalar_t<T, U, V> clamp(T value, U minimum, V maximum) noexcept {
  return math::min(math::max(value, minimum), maximum);
}

template <glm::length_t L, glm::qualifier Q, typename T, typename U, typename V>
[[nodiscard]] constexpr auto clamp(const glm::vec<L, T, Q>& value, const glm::vec<L, U, Q>& minimum,
                                   const glm::vec<L, V, Q>& maximum) noexcept {
  glm::vec<L, common_scalar_t<T, U, V>, Q> result{0};
  for (glm::length_t i = 0; i < L; ++i)
    result[i] = math::clamp(value[i], minimum[i], maximum[i]);
  return result;
}

template <typename T, typename U, typename Amount>
  requires(std::is_arithmetic_v<T> && std::is_arithmetic_v<U> && std::is_arithmetic_v<Amount>)
[[nodiscard]] constexpr common_scalar_t<T, U, Amount> lerp(T lhs, U rhs, Amount amount) noexcept {
  return lhs + (rhs - lhs) * amount;
}

template <glm::length_t L, typename T, typename U, typename Amount>
  requires std::is_arithmetic_v<Amount>
[[nodiscard]] constexpr auto lerp(glm::vec<L, T> lhs, glm::vec<L, U> rhs, Amount amount) noexcept {
  using scalar = common_scalar_t<T, U, Amount>;
  using vector_type = glm::vec<L, scalar>;
  return vector_type{lhs} + (vector_type{rhs} - vector_type{lhs}) * static_cast<scalar>(amount);
}

template <typename T, typename U, typename V>
  requires(std::is_arithmetic_v<T> && std::is_arithmetic_v<U> && std::is_arithmetic_v<V>)
[[nodiscard]] constexpr common_scalar_t<T, U, V> smoothstep(T edge0, U edge1, V value) noexcept {
  using result_type = common_scalar_t<T, U, V>;
  const result_type amount =
      clamp((value - edge0) / (edge1 - edge0), result_type{}, result_type{1});
  return amount * amount * (result_type{3} - result_type{2} * amount);
}

} // namespace caors::math
