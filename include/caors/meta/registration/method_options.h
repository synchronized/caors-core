// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/identity/string_name.h"
#include "caors/meta/resolve.h"
#include "caors/meta/value/any.h"

#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta::registration {

/** @brief 一条待写入的反射方法尾部默认实参。 */
struct method_default_argument_entry {
  any value{};
};

/** @brief 一条待写入的反射方法形参名。形参名按从左到右的顺序追加。 */
struct method_parameter_name_entry {
  string_name name{};
  error status{};
};

/** @brief 接管默认值。多个默认值从方法最右侧的形参开始向左依次登记。 */
[[nodiscard]] inline method_default_argument_entry default_argument(any value) {
  return method_default_argument_entry{std::move(value)};
}

/** @brief 复制原生值作为尾部默认实参，注册时检查其类型是否与对应形参匹配。 */
template <typename Value>
[[nodiscard]] method_default_argument_entry default_argument(Value&& value) {
  using value_type = std::remove_cvref_t<Value>;
  static_assert(std::is_copy_constructible_v<value_type>);
  return default_argument(
      any::copy_from_raw(meta::resolve<value_type>(), std::addressof(value)));
}

/** @brief 从左到右登记形参名。名称驻留失败时，注册器会收到对应错误。 */
[[nodiscard]] inline method_parameter_name_entry parameter_name(std::string_view name) {
  method_parameter_name_entry entry;
  entry.name = string_name::try_intern(name, entry.status);
  return entry;
}

} // namespace caors::meta::registration
