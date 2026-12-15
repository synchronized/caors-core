// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_id.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/native_type_ops.h"
#include <span>

namespace caors::meta::detail {

/** @brief 原生类型的静态描述，各注册代共享。仅可借用的类型具有布局但没有拥有存储表。 */
struct type_descriptor {
  std::size_t size;
  std::size_t alignment;
  const caors::storage_ops* storage;
  native_type_ops native;
  std::span<const cap::detail::capability_entry> intrinsic;
  // 显式名只受声明名约束；传空名时解析声明名或组合名。
  result<string_name> (*resolve_name)(string_name proposed) noexcept;
  // 标准 string_view 的路径键须持有文本副本，跨模块通过创建方读取原视图。
  std::string_view (*borrowed_text)(const void*) noexcept {};

  // 模板静态描述与回退记录同寿命，按擦除后的描述重新绑定也无需分配。
  const type_record native_record;

  type_descriptor(type_id key, std::size_t bytes, std::size_t align, const caors::storage_ops* ops,
                  native_type_ops operations,
                  std::span<const cap::detail::capability_entry> bindings,
                  decltype(resolve_name) resolver, stable_type_id stable,
                  decltype(borrowed_text) reader) noexcept
      : size(bytes), alignment(align), storage(ops), native(operations), intrinsic(bindings),
        resolve_name(resolver), borrowed_text(reader), native_record(this, key, stable) {}

  // 复制描述时让内嵌记录指回新对象，不沿用来源对象的地址。
  type_descriptor(const type_descriptor& other) noexcept
      : type_descriptor(other.native_record.id, other.size, other.alignment, other.storage,
                        other.native, other.intrinsic, other.resolve_name,
                        other.native_record.stable_id, other.borrowed_text) {}

  [[nodiscard]] CAORS_API bool matches(const type_descriptor& other) const noexcept;
  [[nodiscard]] CAORS_API const void* find_capability(type_id key) const noexcept;
};
} // namespace caors::meta::detail
