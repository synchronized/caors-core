// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_IDENTITY_REFERENCE_MODEL_H_
#define CAORS_META_CAP_IDENTITY_REFERENCE_MODEL_H_

#include "caors/base/native_identity.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/identity_reference/traits.h"
#include "caors/meta/cap/model.h"

namespace caors::meta::cap {
/** @brief 从领域提供的宿主、共享域、声明目标及强类型读写函数生成显式注册绑定。 */
template <typename Traits>
  requires Traits::enabled && base::shared_native_type<typename Traits::domain_type>
struct capability_model<identity_reference, Traits> {
  using native = typename Traits::value_type;
  static capability_binding<identity_reference> make() {
    const auto domain = base::type_id_of<typename Traits::domain_type>();
    if (!domain)
      return {};
    identity_reference_ops ops{};
    ops.read = [](const void* p) -> base::guid {
      return Traits::read(*static_cast<const native*>(p));
    };
    if constexpr (requires(native& ref, base::guid id) {
                    { Traits::write(ref, id) } -> std::convertible_to<bool>;
                  })
      ops.write = [](void* p, base::guid id) -> bool {
        return Traits::write(*static_cast<native*>(p), id);
      };
    return {ops, {*domain, &detail::related_type<typename Traits::target_type>}};
  }
};
} // namespace caors::meta::cap

#endif
