// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_identity.h"

using namespace caors;
guid peer_guid() noexcept;
static_assert(identity::declared_type_name<const math::vec3&>() == "caors.math.vec3");
static_assert(identity::declared_type_guid<math::vec3>() ==
              guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"));
static_assert(identity::declared_type_guid<math::dvec3>() !=
              identity::declared_type_guid<math::vec3>());
static_assert(identity::declared_type_name<math::iaabb>() == "caors.math.iaabb");

int main() { return peer_guid() == identity::declared_type_guid<math::vec3>() ? 0 : 1; }
