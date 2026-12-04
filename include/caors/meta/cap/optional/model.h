// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_OPTIONAL_MODEL_H_
#define CAORS_META_CAP_OPTIONAL_MODEL_H_

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/detail/native_type_ops_model.h"
namespace caors::meta::cap {
/** @brief 将可空对象的强类型操作装配成不可变绑定。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<optional, Traits> {
  using host = typename Traits::value_type;
  using element = typename Traits::element_type;
  static capability_binding<optional> make() {
    optional_ops ops{};
    ops.has_value = [](const void* p) { return Traits::has_value(*static_cast<const host*>(p)); };
    ops.value = [](const void* p) -> const void* {
      return Traits::value(*static_cast<const host*>(p));
    };
    if constexpr (requires(host& h) { Traits::mutable_value(h); })
      ops.mutable_value = [](void* p) -> void* {
        return Traits::mutable_value(*static_cast<host*>(p));
      };
    if constexpr (requires(host& h) { Traits::reset(h); })
      ops.reset = [](void* p) { return Traits::reset(*static_cast<host*>(p)); };
    if constexpr ((std::is_move_constructible_v<element> ||
                   meta::detail::meta_copy_constructible<element>::value) &&
                  requires(host& h, element& e) { Traits::emplace(h, e); })
      ops.emplace = [](void* p, void* v) {
        return Traits::emplace(*static_cast<host*>(p), *static_cast<element*>(v));
      };
    return {ops, {&detail::related_type<element>}};
  }
};
} // namespace caors::meta::cap

#endif
