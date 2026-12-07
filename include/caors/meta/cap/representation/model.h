// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/cap/representation/traits.h"
#include "caors/meta/value/detail/any_construction.h"
namespace caors::meta::cap {
/** @brief 将强类型的单步转换装配成绑定；转换可返回目标原生值或 result。 */
template <typename Traits>
  requires Traits::enabled
struct model<representation, Traits> {
  using native = typename Traits::value_type;
  using rep = typename Traits::representation_type;
  static binding<representation> make() {
    representation_ops ops{};
    if constexpr (requires(const native& n) { Traits::to_representation(n); })
      ops.to = [](const const_any_ref& src, meta::type dest,
                  caors::memory::memory_resource* r) -> result<any> {
        auto* n = src.try_get<native>();
        if (!n)
          return unexpected{error{registration_errc::invalid_type}};
        return meta::detail::any_construction::convert<rep>(
            dest, r, [&] { return Traits::to_representation(*n); });
      };
    if constexpr (requires(const rep& v) { Traits::from_representation(v); })
      ops.from = [](const const_any_ref& src, meta::type dest,
                    caors::memory::memory_resource* r) -> result<any> {
        auto* v = src.try_get<rep>();
        if (!v)
          return unexpected{error{registration_errc::invalid_type}};
        return meta::detail::any_construction::convert<native>(
            dest, r, [&] { return Traits::from_representation(*v); });
      };
    return {ops, {type_id_of<rep>(), &detail::related_type<rep>}};
  }
};
} // namespace caors::meta::cap
