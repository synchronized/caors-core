// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/sequence/contract.h"
namespace caors::meta::cap::detail {
/** @brief 通过同一个入口访问真实元素或临时代理值。回调不得保存元素地址。 */
template <typename Visit>
[[nodiscard]] bool visit_sequence_element(const sequence_ops& ops, const void* host,
                                          std::size_t index, Visit&& visit) {
  if (!host)
    return false;
  if (ops.read_proxy) {
    auto invoke = [&](const void* value) { visit(value); };
    return ops.read_proxy(host, index, &invoke, [](void* context, const void* value) {
      (*static_cast<decltype(invoke)*>(context))(value);
    });
  }
  const auto* value = ops.element_const ? ops.element_const(host, index) : nullptr;
  if (!value)
    return false;
  visit(value);
  return true;
}

} // namespace caors::meta::cap::detail
