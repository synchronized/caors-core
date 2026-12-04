// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_DETAIL_RELATED_TYPE_H_
#define CAORS_META_CAP_DETAIL_RELATED_TYPE_H_

#include "caors/meta/detail/native_type_descriptor_fwd.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/detail/type_view.h"
namespace caors::meta::cap::detail {
/** @brief 在宿主所属注册代延迟解析关联的原生类型。 */
template <typename T> meta::type related_type(const meta::type& owner) noexcept {
  return owner ? meta::detail::resolve_native_type<T>(meta::detail::type_access::registry_of(owner))
               : meta::type{};
}
} // namespace caors::meta::cap::detail

#endif
