// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_REPRESENTATION_MODEL_H_
#define CAORS_META_CAP_REPRESENTATION_MODEL_H_

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/cap/representation/traits.h"
#include "caors/meta/detail/constructor_access.h"
namespace caors::meta::cap {
/** @brief 将强类型的单步转换装配成绑定；转换可返回目标原生值或 result。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<representation, Traits> {
  using native = typename Traits::value_type;
  using rep = typename Traits::representation_type;
  static capability_binding<representation> make() {
    representation_ops ops{};
    if constexpr (requires(const native& n) { Traits::to_representation(n); })
      ops.to = [](const any_ref& src, meta::type dest, memory_resource* r) -> result<any> {
        auto* n = src.try_get<native>();
        if (!n)
          return unexpected{error{registration_errc::invalid_type}};
        return meta::detail::constructor_access::convert<rep>(
            dest, r, [&] { return Traits::to_representation(*n); });
      };
    if constexpr (requires(const rep& v) { Traits::from_representation(v); })
      ops.from = [](const any_ref& src, meta::type dest, memory_resource* r) -> result<any> {
        auto* v = src.try_get<rep>();
        if (!v)
          return unexpected{error{registration_errc::invalid_type}};
        return meta::detail::constructor_access::convert<native>(
            dest, r, [&] { return Traits::from_representation(*v); });
      };
    return {ops, {meta::detail::static_type_id<rep>(), &detail::related_type<rep>}};
  }
};
} // namespace caors::meta::cap

#endif
