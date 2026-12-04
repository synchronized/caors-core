// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/base/vector.h"
#include "caors/meta/detail/parent_cast_ops.h"
#include "caors/meta/property.h"

namespace caors::meta::detail {

/** @brief 类型级权限；具体位置还受宿主只读性约束。 */
struct property_permissions {
  bool readable{};
  bool const_borrow{};
  bool mutable_borrow{};
  bool copy_write{};
  bool move_write{};
  bool has_setter{};
};

class property_binding final {
public:
  static result<property_binding> compile(const type& host, const property& member);
  value_ref bind(any_ref host) const;
  const_value_ref bind(const_any_ref host) const;
  const type& value_type() const noexcept { return value_type_; }
  const property_permissions& access() const noexcept { return permissions_; }

private:
  template <bool Mutable>
  basic_value_ref<Mutable> bind_host(typename basic_value_ref<Mutable>::host_ref host) const;
  const property_record* record_{};
  type owner_{};
  type declaring_{};
  type value_type_{};
  std::span<const parent_cast_ops> base_path_{};
  property_permissions permissions_{};
};
} // namespace caors::meta::detail
