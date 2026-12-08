// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/type/descriptor_model.h"
#include "caors/meta/detail/type/resolve_native_type.h"

namespace caors::meta {

/**
 * @brief 解析 C++ 类型视图；类型不要求已经显式注册。
 *
 * 在给定注册表中优先返回注册记录，未登记时返回属于该注册表的原生类型视图。
 */
template <typename T> [[nodiscard]] type resolve(const registry& registry) {
  return detail::resolve_native_type<T>(&registry);
}

/** @brief 获取无注册代的原生类型视图，只提供原生描述和固有能力。 */
template <typename T> [[nodiscard]] type resolve() {
  return detail::resolve_native_type<T>(nullptr);
}

} // namespace caors::meta
