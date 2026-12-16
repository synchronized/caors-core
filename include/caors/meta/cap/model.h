// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <concepts>
#include <type_traits>

namespace caors::meta::cap {
/** @brief 按 Contract 偏特化，将强类型 Traits 装配为 binding。 */
template <typename Contract, typename Traits> struct model;
namespace detail {
// 只读重载也能接受可写宿主，只有精确返回可写元素地址才能装配写入入口。
template <typename Pointer, typename Element>
concept writable_element_pointer = std::same_as<Pointer, std::remove_cv_t<Element>*>;

template <typename Contract, typename Traits> const auto& intrinsic_binding() {
  static const auto binding = model<Contract, Traits>::make();
  return binding;
}
// 适配器生成的批量操作只对原映射有效。显式修改元素、键或类型配置后应走新绑定。
template <typename Contract, typename Traits, typename Binding>
bool matches_model(const Binding& selected) {
  const auto& model = intrinsic_binding<Contract, Traits>();
  return selected.ops == model.ops && selected.data == model.data;
}
} // namespace detail
} // namespace caors::meta::cap
