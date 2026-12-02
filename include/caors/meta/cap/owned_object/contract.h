// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/containers.h"
#include "caors/base/type_id.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

namespace caors::meta::cap {
/** @brief 借用完整对象、查询实际类型和移交独占句柄的操作表。 */
struct owned_object_ops {
  base::type_id (*dynamic_id)(const void*) noexcept = nullptr;
  const void* (*address)(const void*) noexcept = nullptr;
  void* (*mutable_address)(void*) noexcept = nullptr;
  void (*reset)(void*) noexcept = nullptr;
  void (*install)(void*, void*) noexcept = nullptr;
};
/** @brief 候选由实际原生类型显式登记，可同时服务于多个基类。 */
struct owned_object_data {
  capability_key candidate_key{};
  meta::type (*base_type)(const meta::type&) noexcept = nullptr;
};
namespace detail {
template <typename Base> struct owned_candidate_key;
struct owned_candidate {
  capability_key owner_key{};
  void (*create)(void*) = nullptr;
};
/** @brief 一个派生类型显式授权的所有 Owner 及其创建函数，随注册记录一起冻结。 */
struct owned_candidate_declarations {
  explicit owned_candidate_declarations(base::memory_resource* resource)
      : entries(base::allocator<owned_candidate>{resource}) {}
  base::vector<owned_candidate> entries;
  [[nodiscard]] const owned_candidate* find(capability_key key) const noexcept {
    for (const auto& entry : entries)
      if (entry.owner_key == key)
        return &entry;
    return nullptr;
  }
};
}
template <typename T> struct owned_object_traits;
class owned_object_facade;
template <access> class owned_object_view;
/** @brief 动态类型与完整对象地址配对的独占所有者。 */
struct owned_object {
  template <typename T> using traits_type = owned_object_traits<T>;
  using ops_type = owned_object_ops;
  using data_type = owned_object_data;
  using facade_type = owned_object_facade;
  template <access A> using view_type = owned_object_view<A>;
  static bool validate(const capability_binding<owned_object>& b) noexcept {
    return b.ops.dynamic_id && b.ops.address && b.data.base_type && b.data.candidate_key;
  }
};
} // namespace caors::meta::cap
