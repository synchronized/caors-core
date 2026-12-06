// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <array>
#include <cstdint>
#include <memory>
#include <type_traits>

namespace p03 {
using id = std::uint64_t;
enum class binding { added, duplicate, conflict, missing };

template <class T> struct shared_key;
namespace detail {
// 同一 ABI 内，typedef 使用底层 C++ 类型首次出现的槽位。
template <class... Types> struct scalar_types {
  static constexpr std::size_t count = sizeof...(Types);
  template <class T> static consteval std::size_t slot() {
    constexpr std::array matches{std::is_same_v<std::remove_cvref_t<T>, Types>...};
    for (std::size_t i = 0; i < count; ++i)
      if (matches[i])
        return i;
    return count;
  }
  static constexpr std::array slots{slot<Types>()...};
};

using scalars =
    scalar_types<bool, int, unsigned int, float, double, std::int8_t, std::uint8_t, std::int16_t,
                 std::uint16_t, std::int32_t, std::uint32_t, std::int64_t, std::uint64_t>;
using scalar_table = std::array<id, scalars::count>;

// 标记只在所属模块域内比较。跨翻译单元合并同一类型的标记，跨加载世代重新建域。
template <class T> CAORS_LOCAL inline unsigned char marker{};
template <class T> CAORS_LOCAL const void* token() noexcept {
  return &marker<std::remove_cvref_t<T>>;
}
}

class domain {
public:
  CAORS_API domain();
  CAORS_API ~domain();
  domain(const domain&) = delete;
  domain& operator=(const domain&) = delete;

  template <class T> CAORS_LOCAL id query() {
    if constexpr (std::is_void_v<std::remove_cvref_t<T>>)
      return 0;
    if (const id value = scalar_id<T>())
      return value;
    return resolve(detail::token<T>());
  }
  template <class T> CAORS_LOCAL shared_key<T> declare_shared() {
    static_assert(!std::is_void_v<T> && std::is_same_v<T, std::remove_cvref_t<T>>);
    if (const id value = scalar_id<T>())
      return shared_key<T>{value};
    return shared_key<T>{declare(detail::token<T>())};
  }
  template <class T> CAORS_LOCAL binding bind(shared_key<T> key) {
    if (!key)
      return binding::missing;
    if (const id value = scalar_id<T>())
      return value == key.value ? binding::duplicate : binding::conflict;
    return attach(detail::token<T>(), key.value);
  }

private:
  template <class T> CAORS_LOCAL id scalar_id() const noexcept {
    constexpr auto slot = detail::scalars::slot<T>();
    if constexpr (slot < detail::scalars::count)
      return scalars_[slot];
    return 0;
  }
  const detail::scalar_table& scalars_;
  struct state;
  std::unique_ptr<state> state_;
  CAORS_API id resolve(const void* token);
  CAORS_API id declare(const void* token);
  CAORS_API binding attach(const void* token, id key);
};

template <class T> struct shared_key {
  shared_key() = default;
  explicit operator bool() const noexcept { return value != 0; }

private:
  friend class domain;
  explicit shared_key(id v) : value(v) {}
  id value{};
};
}
