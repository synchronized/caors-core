// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/type_id.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/identity_reference/traits.h"
#include "caors/meta/cap/model.h"

namespace caors::meta::cap {
/** @brief 从领域提供的宿主、引用域、声明目标及强类型读写函数生成显式注册绑定。 */
template <typename Traits>
  requires Traits::enabled && (!std::is_void_v<std::remove_cvref_t<typename Traits::domain_type>>)
struct model<identity_reference, Traits> {
  using native = typename Traits::value_type;
  static binding<identity_reference> make() {
    const auto domain = identity::type_id_of<typename Traits::domain_type>();
    identity_reference_ops ops{};
    ops.read = [](const void* p) -> identity::guid {
      return Traits::read(*static_cast<const native*>(p));
    };
    if constexpr (requires(native& ref, identity::guid id) {
                    { Traits::write(ref, id) } -> std::convertible_to<bool>;
                  })
      ops.write = [](void* p, identity::guid id) -> bool {
        return Traits::write(*static_cast<native*>(p), id);
      };
    return {ops, {domain, &detail::related_type<typename Traits::target_type>}};
  }
};
} // namespace caors::meta::cap
