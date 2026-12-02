// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_MODEL_H_
#define CAORS_META_CAP_MODEL_H_

namespace caors::meta::cap {
/** @brief 按 Contract 偏特化，将强类型 Traits 装配为 capability_binding。 */
template <typename Contract, typename Traits> struct capability_model;
namespace detail {
template <typename Contract, typename Traits> const auto& intrinsic_binding() {
  static const auto binding = capability_model<Contract, Traits>::make();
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

#endif
