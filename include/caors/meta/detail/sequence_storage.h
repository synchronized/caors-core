// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/guid.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/type.h"

#include <span>

namespace caors::meta::detail {
/** @brief 通过同一个入口访问真实元素或临时代理值。回调不得保存元素地址。 */
template <typename Visit>
[[nodiscard]] bool visit_sequence_element(const cap::sequence_ops& ops, const void* host,
                                          std::size_t index, Visit&& visit) {
  if (!host)
    return false;
  if (ops.read_proxy) {
    auto invoke = [&](const void* value) { visit(value); };
    return ops.read_proxy(host, index, &invoke, [](void* context, const void* value) {
      (*static_cast<decltype(invoke)*>(context))(value);
    });
  }
  const auto* value = ops.element ? ops.element(host, index) : nullptr;
  if (!value)
    return false;
  visit(value);
  return true;
}

// 原生存储的批量操作只适用于同一原生绑定，显式注册的映射必须走其所选协议。
struct sequence_storage {
  bool (*replace_identified)(void*, std::span<const base::guid>, std::span<void* const>) = nullptr;
  using visitor = bool (*)(void*, const void*);
  bool (*walk)(const void*, void*, visitor) = nullptr;
  bool (*replace)(void*, std::span<void* const>) = nullptr;
};

inline const sequence_storage*
native_sequence_storage(const type& owner,
                        const cap::capability_binding<cap::sequence>* binding) noexcept {
  if (!binding || binding != find_type_static_capability(owner, cap::contract_id<cap::sequence>()))
    return nullptr;
  return static_cast<const sequence_storage*>(
      find_type_static_capability(owner, capability_key_of<sequence_storage>()));
}
} // namespace caors::meta::detail
