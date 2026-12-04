// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_TYPE_VIEW_H_
#define CAORS_META_DETAIL_TYPE_VIEW_H_

#include "caors/meta/type.h"

namespace caors::meta::detail {

/** @brief 使用指定注册表创建已注册或固有 C++ 类型的借用视图。 */
[[nodiscard]] CAORS_API type make_type_view(registry& registry, type_id id,
                                            const type_record* fallback) noexcept;
[[nodiscard]] CAORS_API type make_type_view(const registry& registry, type_id id,
                                            const type_record* fallback) noexcept;

} // namespace caors::meta::detail

#endif
