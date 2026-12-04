// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_ASSOCIATIVE_MODEL_H_
#define CAORS_META_CAP_ASSOCIATIVE_MODEL_H_

#include "caors/meta/cap/associative/contract.h"
#include "caors/meta/cap/detail/keyed_iteration_model.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/detail/native_type_ops_model.h"
namespace caors::meta::cap {
/** @brief 擦除强类型的键访问操作，生成完整协议绑定。 */
template <typename Traits>
  requires Traits::enabled &&
           meta::detail::meta_copy_constructible<typename Traits::key_type>::value
struct capability_model<associative, Traits> {
  using C = typename Traits::value_type;
  using key = typename Traits::key_type;
  using mapped = typename Traits::mapped_type;
  static bool visit(const void* p, void* ctx, detail::keyed_container_ops::visitor visitor) {
    return Traits::visit(*static_cast<const C*>(p), [&](const key& k, const mapped& v) {
      return visitor(ctx, std::addressof(k), std::addressof(v));
    });
  }
  static capability_binding<associative> make() {
    associative_ops ops{};
    associative_data data{};
    if constexpr (requires { Traits::owns_elements; })
      data.owns_elements = Traits::owns_elements;
    if constexpr (requires { Traits::complete_coverage; })
      data.complete_coverage = Traits::complete_coverage;
    ops.size = [](const void* p) { return Traits::size(*static_cast<const C*>(p)); };
    ops.visit = &visit;
    ops.iteration = detail::iteration_for<Traits, true, &visit>();
    ops.contains = [](const void* p, const void* k) {
      return Traits::contains(*static_cast<const C*>(p), *static_cast<const key*>(k));
    };
    if constexpr (requires(C& c, const key& k) { Traits::erase(c, k); })
      ops.erase = [](void* p, const void* k) {
        return Traits::erase(*static_cast<C*>(p), *static_cast<const key*>(k));
      };
    ops.find = [](const void* p, const void* k) -> const void* {
      return Traits::find(*static_cast<const C*>(p), *static_cast<const key*>(k));
    };
    if constexpr (requires(C& c, const key& k) { Traits::find_mutable(c, k); })
      ops.find_mutable = [](void* p, const void* k) -> void* {
        return Traits::find_mutable(*static_cast<C*>(p), *static_cast<const key*>(k));
      };
    if constexpr ((std::is_move_constructible_v<mapped> ||
                   meta::detail::meta_copy_constructible<mapped>::value) &&
                  requires(C& c, const key& k, mapped& v) { Traits::insert_unique(c, k, v); })
      ops.insert = [](void* p, const void* k, void* v) {
        return Traits::insert_unique(*static_cast<C*>(p), *static_cast<const key*>(k),
                                     *static_cast<mapped*>(v));
      };
    data.key_type = &detail::related_type<key>;
    data.mapped_type = &detail::related_type<mapped>;
    if constexpr (requires { Traits::bulk_operations(std::type_identity<Traits>{}); })
      data.select_bulk = [](const capability_binding<associative>& binding) {
        return detail::matches_model<associative, Traits>(binding)
                   ? Traits::bulk_operations(std::type_identity<Traits>{})
                   : nullptr;
      };
    return {ops, data};
  }
};
} // namespace caors::meta::cap

#endif
