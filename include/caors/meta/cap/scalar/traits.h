// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {

/** @brief 宿主的标量适配声明。
 * 启用的适配提供 value_type、canonical_type 和不抛异常的 read(host, out)。
 * 可选 write(host, value) 写入匹配的规范值，整数可用 accept(value) 预检范围。
 * 可选 construct(value) 返回原生值或 result，用于直接构造独立候选。
 * 除字符串写入外，读写和预检均须不抛异常。借用输入文本的适配须声明 string_borrows_input。
 */
template <typename T> struct scalar_traits {
  static constexpr bool enabled = false;
};

} // namespace caors::meta::cap
