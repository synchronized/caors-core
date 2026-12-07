// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::core {
/** @brief 在调用方提供的存储上管理对象寿命。回调所在模块须活过所有借用者。 */
struct storage_ops {
  using copy_fn = void (*)(void*, const void*, caors::memory::memory_resource*);
  std::size_t size;
  std::size_t alignment;
  void (*destroy)(void*) noexcept;
  copy_fn copy_construct;
  // 目标必须与源不重叠。成功搬迁后源对象寿命结束。
  void (*relocate_nothrow)(void*, void*) noexcept;
};

namespace detail {
template <typename T> void destroy_at_reverse(T* object) noexcept {
  if constexpr (std::is_bounded_array_v<T>) {
    for (std::size_t i = std::extent_v<T>; i > 0; --i)
      destroy_at_reverse(std::addressof((*object)[i - 1]));
  } else {
    std::destroy_at(object);
  }
}
}
/** @brief 为类型生成静态存储表。复制入口由了解类型复制约束的适配者提供。 */
template <typename T, storage_ops::copy_fn Copy = nullptr>
  requires std::is_nothrow_destructible_v<T>
const storage_ops& storage_ops_for() noexcept {
  static constexpr storage_ops table = [] {
    storage_ops result{sizeof(T), alignof(T),
                       [](void* p) noexcept { detail::destroy_at_reverse(static_cast<T*>(p)); },
                       Copy, nullptr};
    if constexpr (std::is_nothrow_move_constructible_v<T>) {
      result.relocate_nothrow = [](void* dest, void* source) noexcept {
        auto* object = static_cast<T*>(source);
        std::construct_at(static_cast<T*>(dest), std::move(*object));
        std::destroy_at(object);
      };
    }
    return result;
  }();
  return table;
}
} // namespace caors::core
