// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/associative/model.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/cap/enumeration/model.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/optional/model.h"
#include "caors/meta/cap/owned_object/model.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/sequence_identity/model.h"
#include "caors/meta/cap/set/model.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/model.h"
#include "caors/meta/cap/variant/model.h"
#include "caors/meta/cap/variant/traits.h"
#include "caors/meta/cap/wrapper/traits.h"

#include <array>

namespace caors::meta::cap::detail {
template <typename C, typename T>
using intrinsic_model = cap::capability_model<C, typename C::template traits_type<T>>;
template <typename C, typename T>
inline constexpr bool has_intrinsic_model = requires { intrinsic_model<C, T>::make(); };

template <typename T, typename... Contracts> const auto& intrinsic_entries() {
  static_assert(!cap::sequence_identity_traits<T>::enabled || cap::sequence_traits<T>::enabled);
  static const auto entries = [] {
    std::array<capability_entry, (std::size_t{0} + ... + has_intrinsic_model<Contracts, T>)> out{};
    std::size_t index = 0;
    auto add = [&]<typename C>() {
      if constexpr (has_intrinsic_model<C, T>)
        out[index++] = {cap::contract_id<C>(),
                        &cap::detail::intrinsic_binding<C, typename C::template traits_type<T>>()};
    };
    (add.template operator()<Contracts>(), ...);
    return out;
  }();
  return entries;
}

template <typename T> const auto& intrinsic_capabilities() {
  return intrinsic_entries<T, cap::scalar, cap::enumeration, cap::sequence, cap::sequence_identity,
                           cap::associative, cap::set, cap::tuple, cap::optional, cap::variant,
                           cap::owned_object>();
}
} // namespace caors::meta::cap::detail
