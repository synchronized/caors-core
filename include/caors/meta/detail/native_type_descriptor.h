// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/type_id.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/native_type_ops.h"
#include <span>

namespace caors::meta::detail {
class type_record;

/** @brief 原生类型的静态描述，各注册代共享。仅可借用的类型具有布局但没有拥有存储表。 */
struct native_type_descriptor {
  type_id id;
  std::size_t size;
  std::size_t alignment;
  const core::storage_ops* storage;
  native_type_ops native;
  std::span<const cap::detail::capability_entry> intrinsic;
  // 换代时只借用静态原生记录，避免把源注册代的数据带入目标代。
  const type_record* (*native_record)() noexcept;
};
} // namespace caors::meta::detail
