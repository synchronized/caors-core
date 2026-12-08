// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/detail/method/overload_set_data.h"
#include "caors/meta/detail/property_data.h"

namespace caors::meta::detail {

/** @brief 注册表内部保存的 module 数据，用于全局属性和全局函数。 */
class module_data final {
public:
  module_data(string_name name, memory::memory_resource* resource)
      : name_(name), properties_(memory::allocator<property_data>{resource}),
        methods_(memory::allocator<overload_set_data>{resource}) {}

  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const property_data> properties() const noexcept { return properties_; }
  [[nodiscard]] std::span<const overload_set_data> methods() const noexcept { return methods_; }
  [[nodiscard]] const property_data* find_property(string_name name) const noexcept;
  [[nodiscard]] const overload_set_data* find_method(string_name name) const noexcept;
  [[nodiscard]] error add_property(property_data property);
  [[nodiscard]] error add_method(method_data method);

private:
  string_name name_{};
  caors::containers::vector<property_data> properties_{};
  caors::containers::vector<overload_set_data> methods_{};
};

} // namespace caors::meta::detail
