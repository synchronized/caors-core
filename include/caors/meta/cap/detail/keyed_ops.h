// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_DETAIL_KEYED_OPS_H_
#define CAORS_META_CAP_DETAIL_KEYED_OPS_H_

#include "caors/memory/resource.h"
#include <cstddef>
#include <span>
#include <utility>
namespace caors::core {
class erased_storage;
}

namespace caors::meta::cap::detail {
// 按目标原生键策略准备完整候选，仅与同一原生能力绑定配套使用。
struct keyed_bulk_ops {
  /** @brief 按目标比较器检查候选键，返回首个冲突下标，成功返回键数。 */
  std::size_t (*first_duplicate)(const void*, std::span<void* const>, memory_resource*) = nullptr;
  /** @brief 使用目标分配器和比较器准备完整集合并安装，候选地址仅在调用期间有效。 */
  bool (*replace)(void*, std::span<void* const>, std::span<void* const>) = nullptr;
  [[nodiscard]] bool can_replace() const noexcept { return first_duplicate && replace; }
};

using keyed_visitor = bool (*)(void*, const void*, const void*);
using keyed_visit = bool (*)(const void*, void*, keyed_visitor);

// 迭代器仅从支持跨步借用的适配器产生。记录配套 visit 以识别被替换的映射。
struct keyed_iteration {
  keyed_visit visit;
  void (*open)(core::erased_storage&, const void*, bool);
  void (*copy)(core::erased_storage&, const void*);
  void (*advance)(void*);
  bool (*equal)(const void*, const void*);
  std::pair<const void*, const void*> (*entry)(const void*);
  bool valid_for(keyed_visit selected) const noexcept {
    return visit == selected && open && copy && advance && equal && entry;
  }
};
/** @brief 唯一键容器的完整访问协议。集合的 mapped 地址为空。 */
struct keyed_container_ops {
  bool operator==(const keyed_container_ops&) const = default;
  using visitor = keyed_visitor;
  std::size_t (*size)(const void*) = nullptr;
  /** @brief 同步访问；回调返回 false 即停止。迭代期间宿主须保持有效且不能结构修改。 */
  keyed_visit visit = nullptr;
  const keyed_iteration* iteration = nullptr;
};

} // namespace caors::meta::cap::detail

#endif
