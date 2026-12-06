// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/guid.h"

#include <cstdint>
#include <string_view>

namespace caors::core::detail {
struct scalar_identity {
  std::string_view name;
  base::guid guid;
};

// UUID 一次分配后固定；同一 C++ 类型的所有 typedef 自然选择同一特化。
template <class T> inline constexpr scalar_identity scalar_identity_v{};
template <>
inline constexpr scalar_identity scalar_identity_v<bool>{
    "bool", base::guid::literal("15792a12-3790-4f06-8a13-eeba9368bd7f")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::int8_t>{
    "i8", base::guid::literal("2d64f3d4-eb81-4e16-878b-e9865ef2a884")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::uint8_t>{
    "u8", base::guid::literal("8a38543f-d295-43b3-a7bc-a8ac12c95f0b")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::int16_t>{
    "i16", base::guid::literal("169a1782-7ac0-483a-88de-584995f2cab3")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::uint16_t>{
    "u16", base::guid::literal("057d9136-4790-4e50-be54-bcca60bd8415")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::int32_t>{
    "i32", base::guid::literal("705f4179-7f85-481c-96f4-af6cdc5bc9db")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::uint32_t>{
    "u32", base::guid::literal("8b38e160-f171-4b93-88a5-1e40ad1af0db")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::int64_t>{
    "i64", base::guid::literal("6f47282e-802d-42cf-b6c2-e77946c26cf0")};
template <>
inline constexpr scalar_identity scalar_identity_v<std::uint64_t>{
    "u64", base::guid::literal("8a25cbd8-466b-4840-81fa-99dbbde33e6b")};
template <>
inline constexpr scalar_identity scalar_identity_v<float>{
    "f32", base::guid::literal("a15a5fa2-80d9-4686-a171-b991a736c80a")};
template <>
inline constexpr scalar_identity scalar_identity_v<double>{
    "f64", base::guid::literal("cfccc004-4262-41e0-8342-0d23238a0d7e")};

// long 等原生整数是否为精确宽度整数的别名，由目标 ABI 决定。
template <class T> constexpr std::string_view scalar_name_or(std::string_view fallback) noexcept {
  constexpr auto name = scalar_identity_v<T>.name;
  return name.empty() ? fallback : name;
}
} // namespace caors::core::detail
