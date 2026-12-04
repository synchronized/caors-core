// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/guid.h"
#include "caors/base/string_name.h"
#include "caors/base/type_id.h"
#include "caors/meta/cap/wrapper/traits.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/native_type_ops.h"
#include <span>

namespace caors::meta::detail {

/** @brief 原生类型的静态描述，各注册代共享。仅可借用的类型具有布局但没有拥有存储表。 */
struct native_type_descriptor {
  type_id id;
  std::size_t size;
  std::size_t alignment;
  const core::storage_ops* storage;
  native_type_ops native;
  std::span<const cap::detail::capability_entry> intrinsic;
  string_name name;
  caors::guid guid;
  cap::wrapper_semantics wrapper;
  bool nullable;
  bool name_is_declared;
  type_id wrapped_id;
  const native_type_descriptor* (*wrapped_type)() noexcept;

  [[nodiscard]] bool conflicts_with_name(string_name proposed) const noexcept {
    return name_is_declared && proposed && name != proposed;
  }

  [[nodiscard]] CAORS_API bool matches(const native_type_descriptor& other) const noexcept;
  [[nodiscard]] CAORS_API const void* find_capability(cap::capability_key key) const noexcept;
};
} // namespace caors::meta::detail
