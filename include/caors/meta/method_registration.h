// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/registration_name.h"
#include "caors/meta/detail/type_view.h"
#include "caors/meta/value/any.h"

#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta::registration {

/** @brief 一条待写入的反射方法尾部默认参数。 */
struct method_default_argument_entry {
  any value{};
};

/** @brief 一条待写入的反射方法参数名。参数名按从左到右的顺序追加。 */
struct method_parameter_name_entry {
  string_name name{};
  error status{};
};

/** @brief 创建一条方法默认参数写入项。默认参数按从最右侧参数向左的顺序追加。 */
[[nodiscard]] inline method_default_argument_entry default_argument(any value) {
  return method_default_argument_entry{std::move(value)};
}

/** @brief 创建一条方法默认参数写入项。 */
template <typename Value>
[[nodiscard]] method_default_argument_entry default_argument(Value&& value) {
  using value_type = std::remove_cvref_t<Value>;
  static_assert(std::is_copy_constructible_v<value_type>);
  return default_argument(
      any::copy_from_raw(detail::resolve_native_type<value_type>(nullptr), std::addressof(value)));
}

/** @brief 创建一条方法参数名写入项。参数名按从左到右的顺序追加。 */
[[nodiscard]] inline method_parameter_name_entry parameter_name(std::string_view name) {
  method_parameter_name_entry entry;
  entry.name = detail::registration_name(name, entry.status);
  return entry;
}

} // namespace caors::meta::registration
