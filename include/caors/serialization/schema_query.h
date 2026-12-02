// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_SCHEMA_QUERY_H_
#define CAORS_SERIALIZATION_SCHEMA_QUERY_H_

#include "caors/serialization/types.h"

#include <cstddef>

namespace caors::serialization {

/** @brief 判断指定元类型是否挂载了序列化 schema。 */
[[nodiscard]] CAORS_API bool contains(meta::type type);

/** @brief 获取指定类型上下文中已注册序列化 schema 的数量。 */
[[nodiscard]] CAORS_API std::size_t size(meta::context& context) noexcept;

/** @brief 获取默认类型上下文中已注册序列化 schema 的数量。 */
[[nodiscard]] CAORS_API std::size_t size() noexcept;

} // namespace caors::serialization

#endif
