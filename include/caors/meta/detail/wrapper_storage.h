// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_WRAPPER_STORAGE_H_
#define CAORS_META_DETAIL_WRAPPER_STORAGE_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/wrapper/traits.h"
#include <typeinfo>

namespace caors::meta::detail {

/** @brief 指针或 wrapper 的内部值访问函数表。 */
struct wrapper_storage {
  using const_value_fn = const void* (*)(const void*) noexcept;
  using mutable_value_fn = void* (*)(void*) noexcept;
  // 仅在实际类型不同于声明类型时返回 RTTI，由序列化上下文解析。
  using dynamic_type_fn = const std::type_info* (*)(const void*) noexcept;
  using dynamic_value_fn = const void* (*)(const void*) noexcept;
  using mutable_dynamic_value_fn = void* (*)(void*) noexcept;
  using has_value_fn = bool (*)(const void*) noexcept;
  using reset_fn = bool (*)(void*) noexcept;
  using ensure_value_fn = bool (*)(void*, memory::memory_resource*);
  using emplace_value_fn = bool (*)(void*, void*);
  using set_value_fn = bool (*)(void*, void*) noexcept;
  using set_value_with_context_fn = bool (*)(void*, void*,
                                             const cap::wrapper_set_context&) noexcept;

  const_value_fn value = nullptr;
  mutable_value_fn mutable_value = nullptr;
  dynamic_type_fn dynamic_type = nullptr;
  dynamic_value_fn dynamic_value = nullptr;
  mutable_dynamic_value_fn mutable_dynamic_value = nullptr;
  has_value_fn has_value = nullptr;
  reset_fn reset = nullptr;
  ensure_value_fn ensure_value = nullptr;
  emplace_value_fn emplace_value = nullptr;
  set_value_fn set_value = nullptr;
  set_value_with_context_fn set_value_with_context = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return value != nullptr || mutable_value != nullptr || has_value != nullptr ||
           reset != nullptr || ensure_value != nullptr || emplace_value != nullptr ||
           dynamic_type != nullptr || dynamic_value != nullptr ||
           mutable_dynamic_value != nullptr || set_value != nullptr ||
           set_value_with_context != nullptr;
  }
};

} // namespace caors::meta::detail

#endif
