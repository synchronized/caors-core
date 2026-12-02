// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_TRAITS_H_
#define CAORS_META_CAP_SEQUENCE_TRAITS_H_

namespace caors::meta::cap {

/** @brief 顺序容器适配。可寻址元素提供 element，也可提供 mutable_element。
 * 代理元素改用 read_proxy(container, index) 返回原生元素值；可选 write_proxy(container, index,
 * value) 返回写入是否成功。模型在调用两种代理操作前检查下标。
 * 可选的 visit_elements(container, visitor) 按下标顺序借用元素，visitor 返回 false 时立即停止并返回
 * false。 结构编辑可提供 insert、erase 和 move。move 的目标是最终下标；带身份的适配器须随元素移动
 * GUID。
 */
template <typename T> struct sequence_traits {
  static constexpr bool enabled = false;
};

} // namespace caors::meta::cap

#endif
