// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry_state.h"

namespace caors::meta::detail {
build_diagnostic registry_state::freeze() {
  if (frozen.load(std::memory_order_relaxed))
    return {};
  // 模块在构建前仍可追加函数。若后续建索引失败，下次冻结会重新绑定区间。
  for (auto& entry : modules)
    entry.second.finish_methods();
  if (auto status = build_index(index, types, resource); status.cause.failed())
    return status;
  frozen.store(true, std::memory_order_release);
  return {};
}
} // namespace caors::meta::detail
