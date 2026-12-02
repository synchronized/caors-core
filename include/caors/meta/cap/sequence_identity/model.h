// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTITY_MODEL_H_
#define CAORS_META_CAP_SEQUENCE_IDENTITY_MODEL_H_

#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence_identity/contract.h"

namespace caors::meta::cap {
/** @brief 将带身份的强类型操作装配成独立绑定。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<sequence_identity, Traits> {
  using native = typename Traits::value_type;
  using element = typename Traits::element_type;

  static capability_binding<sequence_identity> make() {
    sequence_identity_ops ops{};
    ops.identity_at = [](const void* p, std::size_t i) noexcept {
      return Traits::identity_at(*static_cast<const native*>(p), i);
    };
    ops.find_index = [](const void* p, base::guid id) noexcept {
      return Traits::find_index(*static_cast<const native*>(p), id);
    };
    if constexpr (requires(native& c, element& e, base::guid id) {
                    Traits::insert_identified(c, 0, id, e);
                  })
      ops.insert = [](void* p, std::size_t i, base::guid id, void* e) {
        return Traits::insert_identified(*static_cast<native*>(p), i, id,
                                         *static_cast<element*>(e));
      };
    sequence_identity_data data{};
    if constexpr (sequence_traits<native>::enabled &&
                  requires(native& c, std::span<const base::guid> ids,
                           std::span<void* const> elements) {
                    Traits::replace_identified(c, ids, elements);
                  })
      data.select_replace = [](const capability_binding<sequence>& seq,
                               const capability_binding<sequence_identity>& identity)
          -> sequence_identity_data::replace_fn {
        if (!detail::matches_model<sequence, sequence_traits<native>>(seq) ||
            !detail::matches_model<sequence_identity, Traits>(identity))
          return nullptr;
        return [](void* host, std::span<const base::guid> ids, std::span<void* const> elements) {
          return Traits::replace_identified(*static_cast<native*>(host), ids, elements);
        };
      };
    return {ops, data};
  }
};
} // namespace caors::meta::cap

#endif
