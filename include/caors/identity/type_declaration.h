// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"

#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>

namespace caors {

/** @brief 类型的编译期声明。名称文本须具有静态存储期，空字段表示未声明。 */
struct type_declaration {
  stable_type_id stable_id{};
  std::string_view name{};
};

/** @brief 在首次查询前特化 value，可仅指定名称或持久身份。 */
template <typename T> struct type_declaration_traits {
  static constexpr type_declaration value{};
};

// 原生整数与定宽类型同型时优先使用下方显式特化，独立类型只保留原生名称。
template <typename T>
  requires std::is_integral_v<T>
struct type_declaration_traits<T> {
  static constexpr type_declaration value = []() constexpr -> type_declaration {
    if constexpr (std::is_same_v<T, char>)
      return {.name = "char"};
    else if constexpr (std::is_same_v<T, signed char>)
      return {.name = "signed_char"};
    else if constexpr (std::is_same_v<T, unsigned char>)
      return {.name = "unsigned_char"};
    else if constexpr (std::is_same_v<T, short>)
      return {.name = "short"};
    else if constexpr (std::is_same_v<T, unsigned short>)
      return {.name = "unsigned_short"};
    else if constexpr (std::is_same_v<T, int>)
      return {.name = "int"};
    else if constexpr (std::is_same_v<T, unsigned int>)
      return {.name = "unsigned_int"};
    else if constexpr (std::is_same_v<T, long>)
      return {.name = "long"};
    else if constexpr (std::is_same_v<T, unsigned long>)
      return {.name = "unsigned_long"};
    else if constexpr (std::is_same_v<T, long long>)
      return {.name = "long_long"};
    else if constexpr (std::is_same_v<T, unsigned long long>)
      return {.name = "unsigned_long_long"};
    else
      return {};
  }();
};

template <> struct type_declaration_traits<long double> {
  static constexpr type_declaration value{.name = "long_double"};
};

// 固定身份只适用于对应的浮点格式。
static_assert(std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits == 24 &&
              sizeof(float) == sizeof(std::uint32_t));
static_assert(std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::digits == 53 &&
              sizeof(double) == sizeof(std::uint64_t));

template <> struct type_declaration_traits<bool> {
  static constexpr type_declaration value{
      stable_type_id::literal("15792a12-3790-4f06-8a13-eeba9368bd7f"), "bool"};
};

template <> struct type_declaration_traits<std::int8_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("2d64f3d4-eb81-4e16-878b-e9865ef2a884"), "i8"};
};

template <> struct type_declaration_traits<std::uint8_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("8a38543f-d295-43b3-a7bc-a8ac12c95f0b"), "u8"};
};

template <> struct type_declaration_traits<std::int16_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("169a1782-7ac0-483a-88de-584995f2cab3"), "i16"};
};

template <> struct type_declaration_traits<std::uint16_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("057d9136-4790-4e50-be54-bcca60bd8415"), "u16"};
};

template <> struct type_declaration_traits<std::int32_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("705f4179-7f85-481c-96f4-af6cdc5bc9db"), "i32"};
};

template <> struct type_declaration_traits<std::uint32_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("8b38e160-f171-4b93-88a5-1e40ad1af0db"), "u32"};
};

template <> struct type_declaration_traits<std::int64_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("6f47282e-802d-42cf-b6c2-e77946c26cf0"), "i64"};
};

template <> struct type_declaration_traits<std::uint64_t> {
  static constexpr type_declaration value{
      stable_type_id::literal("8a25cbd8-466b-4840-81fa-99dbbde33e6b"), "u64"};
};

template <> struct type_declaration_traits<float> {
  static constexpr type_declaration value{
      stable_type_id::literal("a15a5fa2-80d9-4686-a171-b991a736c80a"), "f32"};
};

template <> struct type_declaration_traits<double> {
  static constexpr type_declaration value{
      stable_type_id::literal("cfccc004-4262-41e0-8342-0d23238a0d7e"), "f64"};
};

/** @brief 忽略顶层 cv/ref 读取声明，不查注册表，也不合成名称。 */
template <typename T> [[nodiscard]] constexpr type_declaration declared_type() noexcept {
  return type_declaration_traits<std::remove_cvref_t<T>>::value;
}

/** @brief 读取声明的持久身份，未指定时返回 nil。 */
template <typename T> [[nodiscard]] constexpr stable_type_id declared_stable_type_id() noexcept {
  return declared_type<T>().stable_id;
}

/** @brief 读取声明名称，未指定时返回空视图。 */
template <typename T> [[nodiscard]] constexpr std::string_view declared_type_name() noexcept {
  return declared_type<T>().name;
}

} // namespace caors
