// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTITY_MODEL_H_
#define CAORS_META_CAP_SEQUENCE_IDENTITY_MODEL_H_

#include "caors/meta/cap/model.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include <ranges>

namespace caors::meta::cap {
/** @brief 将带身份的强类型操作装配成独立绑定。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<sequence_identity, Traits> {
  using native = typename Traits::value_type;
  using element = typename Traits::element_type;
  static element& candidate_value(void* value) noexcept { return *static_cast<element*>(value); }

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
    if constexpr (requires(native& c, std::span<const base::guid> ids,
                           std::span<void* const> values) {
                    Traits::replace_identified(c, ids,
                                               values | std::views::transform(&candidate_value));
                  })
      ops.replace = [](void* p, std::span<const base::guid> ids, std::span<void* const> values) {
        return Traits::replace_identified(*static_cast<native*>(p), ids,
                                          values | std::views::transform(&candidate_value));
      };
    return {ops, {}};
  }
};
} // namespace caors::meta::cap

#endif
