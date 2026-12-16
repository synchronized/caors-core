// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "module_store.h"

namespace caors::meta::detail {

module_record& module_store::get_or_create(string_name name) {
  return records_.try_emplace(name, name, records_.get_allocator().resource()).first->second;
}

const module_record* module_store::find(string_name name) const {
  const auto it = records_.find(name);
  return it == records_.end() ? nullptr : &it->second;
}

void module_store::finish() {
  // 后续索引构建失败时仍可追加函数，重试冻结时须重新绑定所有重载区间。
  for (auto& entry : records_)
    entry.second.finish_methods();
}

} // namespace caors::meta::detail
