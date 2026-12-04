// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_TYPE_VIEW_H_
#define CAORS_META_DETAIL_TYPE_VIEW_H_

#include "caors/meta/detail/native_type_descriptor_fwd.h"
#include "caors/meta/type.h"

namespace caors::meta::detail {

/** @brief 使用指定注册表创建已注册或固有 C++ 类型的借用视图。 */
[[nodiscard]] CAORS_API type make_type_view(const registry* context, type_id id,
                                            const native_type_descriptor* fallback) noexcept;

template <typename T> type resolve_native_type(const registry* context) noexcept {
  using value_type = std::remove_cvref_t<T>;
  return make_type_view(context, type_id_of<value_type>(), native_descriptor_of<value_type>());
}

} // namespace caors::meta::detail

#endif
