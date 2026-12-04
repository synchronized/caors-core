// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_TYPE_VIEW_H_
#define CAORS_META_DETAIL_TYPE_VIEW_H_

#include "caors/meta/detail/static_type_record_fwd.h"
#include "caors/meta/type.h"

namespace caors::meta::detail {

/** @brief 使用指定注册表创建已注册或固有 C++ 类型的借用视图。 */
[[nodiscard]] CAORS_API type make_type_view(registry& registry, type_id id,
                                            const type_record* fallback) noexcept;
[[nodiscard]] CAORS_API type make_type_view(const registry& registry, type_id id,
                                            const type_record* fallback) noexcept;

/** @brief 没有注册代时仅读取原生描述，供候选声明校验使用。 */
[[nodiscard]] CAORS_API type make_type_view(const registry* context, type_id id,
                                            const type_record* fallback) noexcept;

template <typename T> type resolve_record_type(const registry* context) noexcept {
  using value_type = std::remove_cvref_t<T>;
  return make_type_view(context, runtime_type_of<value_type>(),
                        static_type_record_ptr_of<value_type>());
}

} // namespace caors::meta::detail

#endif
