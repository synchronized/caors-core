// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_DETAIL_KEYED_OPS_H_
#define CAORS_META_CAP_DETAIL_KEYED_OPS_H_

#include <cstddef>
#include <utility>
namespace caors::core {
class erased_storage;
}

namespace caors::meta::cap::detail {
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
