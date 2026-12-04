// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/native_type_descriptor_model.h"
#include "caors/meta/detail/type_view.h"
#include "caors/meta/registry.h"

#include <string_view>
#include <type_traits>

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

/** @brief 按 C++ 类型查找已注册基础类型；类型未显式注册时返回空视图。 */
template <typename T> [[nodiscard]] type find(const registry& registry) {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  return registry.find_type(type_id_of<value_type>());
}

/** @brief 使用默认注册表按 C++ 类型查找已注册基础类型。 */
template <typename T> [[nodiscard]] type find() { return find<T>(get_registry()); }

/** @brief 按类型 id 查找基础类型。 */
[[nodiscard]] CAORS_API type find(const registry& registry, type_id id);

/** @brief 按稳定 GUID 查找基础类型。 */
[[nodiscard]] CAORS_API type find(caors::guid guid);
[[nodiscard]] CAORS_API type find(const registry& registry, caors::guid guid);

/** @brief 按类型名查找基础类型。 */
[[nodiscard]] CAORS_API type find(std::string_view name);
[[nodiscard]] CAORS_API type find(const registry& registry, std::string_view name);

/** @brief 按类型名查找基础类型。 */
[[nodiscard]] CAORS_API type find(string_name name);
[[nodiscard]] CAORS_API type find(const registry& registry, string_name name);

/** @brief 在全局元数据注册表中判断类型继承关系。 */
[[nodiscard]] CAORS_API bool is_a(type_id id, type_id base_id);
[[nodiscard]] CAORS_API bool is_a(const registry& registry, type_id id, type_id base_id);

} // namespace caors::meta
