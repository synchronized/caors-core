// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "../method/overload_set_record.h"
#include "caors/meta/detail/property/property_record.h"

namespace caors::meta::detail {

/** @brief 注册表内部保存的 module 数据，用于全局属性和全局函数。 */
class module_record final {
public:
  module_record(string_name name, caors::memory_resource* resource)
      : name_(name), properties_(caors::allocator<property_record>{resource}),
        methods_(caors::allocator<overload_set_record>{resource}) {}

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const property_record> properties() const noexcept { return properties_; }
  [[nodiscard]] std::span<const overload_set_record> methods() const noexcept { return methods_; }
  [[nodiscard]] const property_record* find_property(string_name name) const noexcept;
  [[nodiscard]] const overload_set_record* find_method(string_name name) const noexcept;
  [[nodiscard]] error add_property(property_record property);
  [[nodiscard]] error add_method(method_record method);

private:
  string_name name_{};
  caors::vector<property_record> properties_{};
  caors::vector<overload_set_record> methods_{};
};

} // namespace caors::meta::detail
