// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace identity_probe {

using guid = std::array<std::uint8_t, 16>;
struct descriptor {
  std::size_t size;
  std::size_t alignment;
  unsigned abi;
  guid stable;
  bool operator==(const descriptor&) const = default;
};
enum class status { ok, invalid, incompatible, duplicate_guid };
struct registration {
  std::uint64_t id;
  status outcome;
};
registration intern(const char* key, std::size_t length, descriptor spec);

struct shared_value {
  int field;
};
template <typename T> struct declaration;
template <> struct declaration<shared_value> {
  static constexpr std::string_view key = "probe.shared";
  static constexpr guid stable{1};
};
template <typename T>
concept declared = requires {
  { declaration<T>::key } -> std::convertible_to<std::string_view>;
  { declaration<T>::stable } -> std::convertible_to<guid>;
};

// 原子带长度，指针保留目标 cv。用户声明中的标点不能伪造结构节点。
template <typename T> struct identity_key;
template <declared T> struct identity_key<T> {
  static std::string encode() {
    const std::string_view atom = declaration<T>::key;
    return "A" + std::to_string(atom.size()) + ":" + std::string(atom);
  }
  static constexpr guid stable = declaration<T>::stable;
};
template <typename T>
concept encodable = requires { identity_key<T>::encode(); };
template <encodable First, encodable Second> struct identity_key<std::pair<First, Second>> {
  static std::string encode() {
    return "T2" + identity_key<First>::encode() + identity_key<Second>::encode();
  }
  static constexpr guid stable{};
};
template <typename T>
  requires encodable<std::remove_cv_t<T>>
struct identity_key<T*> {
  static std::string encode() {
    std::string key{"P"};
    if constexpr (std::is_const_v<T>)
      key += 'C';
    if constexpr (std::is_volatile_v<T>)
      key += 'V';
    return key + identity_key<std::remove_cv_t<T>>::encode();
  }
  static constexpr guid stable{};
};

template <typename T>
  requires encodable<std::remove_cvref_t<T>>
registration type_id_of() {
  using type = std::remove_cvref_t<T>;
  const auto key = identity_key<type>::encode();
  return intern(key.data(), key.size(),
                {sizeof(type), alignof(type), 1, identity_key<type>::stable});
}

} // namespace identity_probe
