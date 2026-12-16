// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/capability_storage.h"

#include "caors/meta/detail/type/type_record.h"

namespace caors::meta::detail {

// 仅借用构建中的记录。校验通过后才移动载荷，不向扩展暴露存储容器。
class type_editor final {
public:
  explicit type_editor(type_record& record) noexcept : record_(record) {}

  [[nodiscard]] error add_metadata(metadata_entry&& entry);
  [[nodiscard]] error add_property_metadata(string_name property, metadata_entry&& entry);
  [[nodiscard]] error add_capability(cap::detail::capability_data&& binding);

private:
  friend struct extension_entry;
  [[nodiscard]] property_record* find_property(string_name property) noexcept;
  [[nodiscard]] static error append_metadata(metadata_set& target, metadata_entry&& entry);

  // 仅撤销已成功应用的条目，事务保证严格逆序，原载荷槽仍在队列中。
  void undo_metadata(string_name property, metadata_entry& entry) noexcept;
  void undo_capability(cap::detail::capability_data& binding) noexcept;

  type_record& record_;
};

} // namespace caors::meta::detail
