// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/owned_object/owned_object.h"

namespace caors::meta::cap {
/** @brief 从独占句柄的强类型操作生成绑定，保留宿主和对象的写权限。 */
template <typename T>
  requires owned_object_traits<core::owned_object<T>>::enabled
struct capability_model<owned_object, owned_object_traits<core::owned_object<T>>> {
  using host = core::owned_object<T>;
  using traits = owned_object_traits<host>;
  static capability_binding<owned_object> make() {
    using access = core::detail::owned_object_access;
    owned_object_ops ops{};
    ops.dynamic_id = [](const void* p) noexcept {
      return access::dynamic_id(*static_cast<const host*>(p));
    };
    ops.address = [](const void* p) noexcept {
      return access::address(*static_cast<const host*>(p));
    };
    if constexpr (!std::is_const_v<T>)
      ops.mutable_address = [](void* p) noexcept {
        return access::address(*static_cast<host*>(p));
      };
    ops.reset = [](void* p) noexcept { traits::reset(*static_cast<host*>(p)); };
    ops.install = [](void* p, void* v) noexcept {
      traits::install(*static_cast<host*>(p), *static_cast<host*>(v));
    };
    return {ops,
            {capability_key_of<detail::owned_candidate_key<host>>(), &detail::related_type<T>}};
  }
};
} // namespace caors::meta::cap
