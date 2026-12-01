// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/native_identity.h"
#include "caors/traits/type_identity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace identity_probe {

using guid = std::array<std::uint8_t, 16>;
using descriptor = caors::base::detail::native_identity_descriptor;
using status = caors::base::native_identity_status;
using caors::base::detail::intern_native_identity;
struct shared_value {
  int field;
};
struct incompatible_value {
  double field;
};
} // namespace identity_probe

namespace caors::traits {
template <> struct type_identity<identity_probe::shared_value> {
  static constexpr std::string_view shared_key = "probe.shared";
  static constexpr core::type_guid guid() { return core::type_guid{core::guid::from_bytes({1})}; }
};
template <>
struct type_identity<identity_probe::incompatible_value>
    : type_identity<identity_probe::shared_value> {
  static constexpr std::uint32_t abi_revision = 2;
};
} // namespace caors::traits

namespace identity_probe {
using caors::base::type_id_of;
}
