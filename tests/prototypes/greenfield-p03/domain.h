// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <cstdint>
#include <memory>
#include <type_traits>

namespace p03 {
using id = std::uint64_t;
enum class binding { added, duplicate, conflict, missing };

template <class T> struct shared_key;
namespace detail {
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
    return resolve(detail::token<T>());
  }
  template <class T> CAORS_LOCAL shared_key<T> declare_shared() {
    static_assert(!std::is_void_v<T> && std::is_same_v<T, std::remove_cvref_t<T>>);
    return shared_key<T>{declare(detail::token<T>())};
  }
  template <class T> CAORS_LOCAL binding bind(shared_key<T> key) {
    return attach(detail::token<T>(), key.value);
  }

private:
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
