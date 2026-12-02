// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/model.h"
#include <initializer_list>
#include <type_traits>
#include <utility>

namespace caors::meta::cap {
/** @brief 将强类型枚举与有序名称表装配为自包含绑定；登记时检查空名和重名。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<enumeration, Traits> {
  using host = typename Traits::value_type;
  using number = typename Traits::number_type;
  static capability_binding<enumeration>
  make(std::initializer_list<std::pair<std::string_view, host>> entries = {}) {
    capability_binding<enumeration> b{};
    if constexpr (std::is_enum_v<host>)
      b.data.underlying_type = &detail::related_type<std::underlying_type_t<host>>;
    else if constexpr (requires { typename Traits::underlying; })
      b.data.underlying_type = &detail::related_type<typename Traits::underlying>;
    else
      b.data.underlying_type = &detail::related_type<number>;
    b.data.is_signed = std::is_signed_v<number>;
    b.ops.read = [](const void* p) noexcept -> enumeration_number {
      return Traits::read(*static_cast<const host*>(p));
    };
    b.ops.in_range = [](enumeration_number v) noexcept {
      auto n = std::get_if<number>(&v);
      return n && Traits::in_range(*n);
    };
    if constexpr (requires(host& h, number n) { Traits::write(h, n); })
      b.ops.write = [](void* p, enumeration_number v, const enumeration_data& data) noexcept {
        auto n = std::get_if<number>(&v);
        if (!n || !Traits::in_range(*n) || (!Traits::scoped && !data.find(v)))
          return false;
        Traits::write(*static_cast<host*>(p), *n);
        return true;
      };
    for (const auto& [name, value] : entries)
      b.data.entries.push_back({base::string_name{name}, Traits::read(value)});
    return b;
  }
};
} // namespace caors::meta::cap
