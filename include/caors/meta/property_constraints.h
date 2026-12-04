// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/string_name.h"
#include "caors/core/value/value.h"
#include "caors/meta/metadata_set.h"

#include <concepts>
#include <initializer_list>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {

/** @brief 配置校验时要求属性持有有效值。 */
struct property_required {
  bool enabled = true;
};

/** @brief 配置校验时要求文本属性非空。 */
struct property_non_empty {
  bool enabled = true;
};

/** @brief 数值属性的包含式下界。 */
struct property_minimum {
  core::value value;
};

/** @brief 数值属性的包含式上界。 */
struct property_maximum {
  core::value value;
};

/** @brief 配置校验接受的字符串候选；空集合允许任意值。 */
struct property_choices {
  core::value values;
};

/** @brief 显式登记的属性默认值；载荷可以为 null。 */
struct property_default {
  core::value value;
};

namespace detail {
// 约束中的浮点数统一保存为 double，空字符指针沿用空文本语义。
[[nodiscard]] inline core::value constraint_value(const char* text) {
  return core::value{text ? std::string_view{text} : std::string_view{}};
}
[[nodiscard]] inline core::value constraint_value(base::string_name name) {
  return core::value{name.view()};
}
template <std::floating_point T> [[nodiscard]] core::value constraint_value(T value) {
  return core::value{static_cast<double>(value)};
}
template <typename T>
  requires(!std::floating_point<std::remove_cvref_t<T>> &&
           !std::is_convertible_v<T, const char*>)
[[nodiscard]] core::value constraint_value(T&& value) {
  return core::value{std::forward<T>(value)};
}
} // namespace detail

namespace registration {

/** @brief range() 同时登记上下界的参数。两个端点可分别查询。 */
struct property_range {
  property_minimum minimum;
  property_maximum maximum;
};

/** @brief 声明配置属性必须有有效值。 */
[[nodiscard]] inline property_required required(bool enabled = true) { return {enabled}; }

/** @brief 声明配置文本属性不能为空。 */
[[nodiscard]] inline property_non_empty non_empty(bool enabled = true) { return {enabled}; }

/** @brief 声明数值下界，保留已登记的上界。 */
template <typename T> [[nodiscard]] property_minimum range_min(T&& value) {
  return {detail::constraint_value(std::forward<T>(value))};
}

/** @brief 声明数值上界，保留已登记的下界。 */
template <typename T> [[nodiscard]] property_maximum range_max(T&& value) {
  return {detail::constraint_value(std::forward<T>(value))};
}

/** @brief 同时声明数值上下界。 */
template <typename Min, typename Max> [[nodiscard]] property_range range(Min&& min, Max&& max) {
  return {range_min(std::forward<Min>(min)), range_max(std::forward<Max>(max))};
}

/** @brief 声明字符串候选集合。 */
[[nodiscard]] inline property_choices one_of(std::initializer_list<std::string_view> values) {
  base::vector<core::sequence_element> elements;
  elements.reserve(values.size());
  for (auto text : values)
    elements.push_back({{}, core::value{text}});
  return {core::value::sequence(core::sequence_mode::positional, elements).value()};
}

/** @brief 通过值序列声明候选集合。 */
[[nodiscard]] inline property_choices one_of(core::value values) { return {std::move(values)}; }

/** @brief 声明配置或读取缺失字段时使用的默认值。 */
template <typename T> [[nodiscard]] property_default default_value(T&& value) {
  return {detail::constraint_value(std::forward<T>(value))};
}

} // namespace registration

namespace detail {
template <typename T>
concept property_constraint_entry =
    std::same_as<std::remove_cvref_t<T>, property_required> ||
    std::same_as<std::remove_cvref_t<T>, property_non_empty> ||
    std::same_as<std::remove_cvref_t<T>, property_minimum> ||
    std::same_as<std::remove_cvref_t<T>, property_maximum> ||
    std::same_as<std::remove_cvref_t<T>, property_choices> ||
    std::same_as<std::remove_cvref_t<T>, property_default> ||
    std::same_as<std::remove_cvref_t<T>, registration::property_range>;

// 旧登记接口按声明顺序覆盖，新属性代理沿用 metadata_set 的重复类型检查。
template <property_constraint_entry C>
error store_property_constraint(metadata_set& metadata, C&& entry, bool overwrite) {
  using T = std::remove_cvref_t<C>;
  if constexpr (std::same_as<T, registration::property_range>) {
    if (auto status =
            store_property_constraint(metadata, std::forward<C>(entry).minimum, overwrite))
      return status;
    return store_property_constraint(metadata, std::forward<C>(entry).maximum, overwrite);
  } else {
    if (overwrite) {
      if (auto* previous = metadata.find_mutable<T>()) {
        *previous = std::forward<C>(entry);
        return {};
      }
    }
    return metadata.emplace<T>(std::forward<C>(entry));
  }
}
} // namespace detail
} // namespace caors::meta
