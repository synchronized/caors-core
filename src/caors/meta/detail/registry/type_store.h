// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/unordered_map.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/detail/type/type_record.h"

namespace caors::meta::detail {

// 调用方串行构建，成功插入后记录地址稳定。只允许撤销尚未发布的隐式记录。
class type_store final {
public:
  explicit type_store(memory_resource* resource)
      : resource_(resource), records_(decltype(records_)::allocator_type{resource}),
        names_(decltype(names_)::allocator_type{resource}),
        stable_ids_(decltype(stable_ids_)::allocator_type{resource}) {}

  const type_record* find(type_id id) const;
  const type_record* find(string_name name) const;
  const type_record* find(stable_type_id id) const;
  type_record* find_mutable(type_id id);
  error check_insert(const type_record& candidate) const;
  [[nodiscard]] error insert(type_record_ptr& pending);
  void rollback_insert(type_id id) noexcept;
  build_diagnostic validate_indices() const;
  auto size() const noexcept { return records_.size(); }
  auto begin() const { return records_.begin(); }
  auto end() const { return records_.end(); }

private:
  memory_resource* resource_;
  caors::unordered_map<std::uint64_t, type_record_ptr> records_;
  caors::unordered_map<string_name, type_record*> names_;
  caors::unordered_map<stable_type_id, type_record*> stable_ids_;
};

} // namespace caors::meta::detail
