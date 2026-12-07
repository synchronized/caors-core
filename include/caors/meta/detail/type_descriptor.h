// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"
#include "caors/identity/runtime/string_name.h"
#include "caors/identity/runtime/type_id.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/native_type_ops.h"
#include <span>

namespace caors::meta::detail {

/** @brief 原生类型的静态描述，各注册代共享。仅可借用的类型具有布局但没有拥有存储表。 */
struct type_descriptor {
  type_id id;
  std::size_t size;
  std::size_t alignment;
  const core::storage_ops* storage;
  native_type_ops native;
  std::span<const cap::detail::capability_entry> intrinsic;
  result<string_name, std::error_code> (*resolve_name)() noexcept;
  caors::guid guid;
  std::string_view declared_name;

  [[nodiscard]] bool conflicts_with_name(string_name proposed) const noexcept {
    return !declared_name.empty() && proposed && declared_name != proposed;
  }

  [[nodiscard]] CAORS_API bool matches(const type_descriptor& other) const noexcept;
  [[nodiscard]] CAORS_API const void* find_capability(type_id key) const noexcept;
};
} // namespace caors::meta::detail
