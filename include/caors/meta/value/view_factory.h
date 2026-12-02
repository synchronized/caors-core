// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_VIEW_FACTORY_H_
#define CAORS_META_VALUE_VIEW_FACTORY_H_

#include "caors/meta/value/pair_view.h"
#include "caors/meta/value/tuple_view.h"

namespace caors::meta {

/** @brief 从运行期引用创建 pair-like 视图。 */
[[nodiscard]] CAORS_API pair_view make_pair_view(any_ref source) noexcept;

/** @brief 从运行期引用创建 tuple-like 视图。 */
[[nodiscard]] CAORS_API tuple_view make_tuple_view(any_ref source) noexcept;

[[nodiscard]] inline pair_view make_pair_view(const_any_ref source) noexcept {
  return make_pair_view(detail::any_ref_access::read_only(source));
}
[[nodiscard]] inline tuple_view make_tuple_view(const_any_ref source) noexcept {
  return make_tuple_view(detail::any_ref_access::read_only(source));
}

} // namespace caors::meta

#endif
