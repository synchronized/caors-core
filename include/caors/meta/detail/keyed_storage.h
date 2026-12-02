// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/type.h"
#include <span>

namespace caors::meta::detail {
// 按目标原生键策略准备完整候选，仅与同一原生能力绑定配套使用。
struct keyed_storage {
  /** @brief 按目标比较器检查候选键，返回首个冲突下标，成功返回键数。 */
  std::size_t (*first_duplicate)(const void*, std::span<void* const>, memory_resource*) = nullptr;
  /** @brief 使用目标分配器和比较器准备完整集合并安装，候选地址仅在调用期间有效。 */
  bool (*replace)(void*, std::span<void* const>, std::span<void* const>) = nullptr;
};

template <typename Contract>
const keyed_storage*
native_keyed_storage(const type& owner,
                     const cap::capability_binding<Contract>* selected) noexcept {
  const auto* native = static_cast<const cap::capability_binding<Contract>*>(
      find_type_static_capability(owner, cap::contract_id<Contract>()));
  if (!selected || !native ||
      (selected != native && (selected->ops != native->ops || selected->data != native->data)))
    return nullptr;
  return static_cast<const keyed_storage*>(
      find_type_static_capability(owner, capability_key_of<keyed_storage>()));
}
} // namespace caors::meta::detail
