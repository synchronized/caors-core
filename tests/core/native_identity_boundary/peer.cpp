// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"

#include <utility>

extern "C" std::uint64_t CAORS_PROBE_ENTRY(bool composite,
                                           const identity_probe::shared_keys& keys) {
  const auto status = composite ? caors::identity::bind_shared_type(keys.composite)
                                : caors::identity::bind_shared_type(keys.value);
  if (status != caors::identity::type_binding::added &&
      status != caors::identity::type_binding::duplicate)
    return 0;
  if (composite) {
    using type = identity_probe::shared_value;
    return caors::type_id_of<std::pair<const type, const volatile type*>>().value();
  }
  return caors::type_id_of<const identity_probe::shared_value&>().value();
}
