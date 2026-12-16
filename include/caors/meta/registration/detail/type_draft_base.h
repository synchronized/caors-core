// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/detail/type/member_indices.h"
#include "caors/meta/detail/type/type_record.h"

#include <memory>

namespace caors::meta::detail {

/** @brief 各类型草稿共用的登记操作。只在候选移交前按局部下标访问已添加的成员。 */
class type_draft_base {
  template <typename T> friend class type_draft;

  type_draft_base(error status, const std::shared_ptr<registry>& target) noexcept
      : status_(status), registry_(target) {}

protected:
  [[nodiscard]] CAORS_API error add_base(parent_cast_ops base);
  [[nodiscard]] CAORS_API result<construction_index>
  add_construction(construction_record&& signature);
  [[nodiscard]] CAORS_API construction_record& construction_at(construction_index index);
  [[nodiscard]] CAORS_API metadata_set& ensure_metadata();
  [[nodiscard]] CAORS_API property_record& property_at(property_index index);
  [[nodiscard]] CAORS_API result<property_index> add_property(property_record property);
  [[nodiscard]] CAORS_API method_record& method_at(method_index position);
  [[nodiscard]] CAORS_API result<method_index> add_method(method_record method);
  [[nodiscard]] CAORS_API error add_nested_type(nested_type_record nested_type);
  [[nodiscard]] CAORS_API error add_owned_capability(
      type_id key, caors::unique_ptr<cap::detail::owned_capability_base> capability);

  error status_;
  std::weak_ptr<registry> registry_;
  type_record_ptr pending_;
};

} // namespace caors::meta::detail
