// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/storage_ops.h"

namespace caors::meta {
/** @brief 在未初始化的目标上值初始化，或向已有原生对象赋值。缺少的操作为空。 */
struct native_type_ops {
  using construct_fn = void (*)(void*, caors::memory::memory_resource*);
  using assign_fn = bool (*)(void*, const void*);
  using move_assign_fn = bool (*)(void*, void*);
  construct_fn value_construct{};
  assign_fn copy_assign{};
  move_assign_fn move_assign{};
};
} // namespace caors::meta
