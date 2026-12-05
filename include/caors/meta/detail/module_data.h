// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/vector.h"
#include "caors/meta/detail/method/overload_set_data.h"
#include "caors/meta/detail/property/data.h"

namespace caors::meta::detail {

/** @brief 注册表内部保存的 module 数据，用于全局属性和全局函数。 */
class module_data final {
public:
  module_data(string_name name, memory::memory_resource* resource)
      : name_(name), properties_(memory::allocator<property_data>{resource}),
        methods_(memory::allocator<overload_set_data>{resource}) {}

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] string_name name() const noexcept { return name_; }
  [[nodiscard]] std::span<const property_data> properties() const noexcept;
  [[nodiscard]] const property_data* find_property_ptr(string_name name) const noexcept;
  [[nodiscard]] error add_property(property_data property);
  [[nodiscard]] std::span<const overload_set_data> methods() const noexcept;
  [[nodiscard]] overload_set_data* mutable_find_method_ptr(string_name name) noexcept;
  [[nodiscard]] const overload_set_data* find_method_ptr(string_name name) const noexcept;
  [[nodiscard]] std::optional<std::size_t> add_method(method_data method);

private:
  string_name name_{};
  vector<property_data> properties_{};
  vector<overload_set_data> methods_{};
};

} // namespace caors::meta::detail
