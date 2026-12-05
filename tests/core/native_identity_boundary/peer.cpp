// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"

#include <utility>

extern "C" std::uint64_t CAORS_PROBE_ENTRY(bool composite) {
  if (composite) {
    using type = identity_probe::shared_value;
    return caors::type_id_of<std::pair<const type, const volatile type*>>().value();
  }
  return caors::type_id_of<const identity_probe::shared_value&>().value();
}
