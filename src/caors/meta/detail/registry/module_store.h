// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../module/module_record.h"
#include "caors/containers/unordered_map.h"

#include <cstddef>

namespace caors::meta::detail {

/** @brief 注册代按名称拥有模块。串行构建时可多次追加，哈希表扩容不影响构建器借用的记录。 */
class module_store final {
public:
  explicit module_store(memory_resource* resource)
      : records_(decltype(records_)::allocator_type{resource}) {}

  [[nodiscard]] module_record& get_or_create(string_name name);
  [[nodiscard]] const module_record* find(string_name name) const;
  [[nodiscard]] std::size_t size() const noexcept { return records_.size(); }
  void finish();

private:
  caors::unordered_map<string_name, module_record> records_;
};

} // namespace caors::meta::detail
