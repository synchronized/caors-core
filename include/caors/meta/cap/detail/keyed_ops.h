// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_DETAIL_KEYED_OPS_H_
#define CAORS_META_CAP_DETAIL_KEYED_OPS_H_

#include "caors/base/memory_resource.h"
#include <span>

namespace caors::meta {
/** @brief 唯一键容器的完整访问协议。集合的 mapped 地址为空。 */
struct keyed_container_ops {
  using visitor = bool (*)(void*, const void*, const void*);
  bool owns_elements = false;
  bool complete_coverage = false;
  std::size_t (*size)(const void*) = nullptr;
  /** @brief 同步访问；回调返回 false 即停止。迭代期间宿主须保持有效且不能结构修改。 */
  bool (*visit)(const void*, void*, visitor) = nullptr;
  /** @brief 按目标比较器检查候选键，返回首个冲突下标，成功返回键数。 */
  std::size_t (*first_duplicate)(const void*, std::span<void* const>, memory_resource*) = nullptr;
  /** @brief 使用目标分配器和比较器准备完整集合并安装，候选地址仅在调用期间有效。 */
  bool (*replace)(void*, std::span<void* const>, std::span<void* const>) = nullptr;
};

} // namespace caors::meta

#endif
