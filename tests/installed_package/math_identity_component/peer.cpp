// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_name.h"
#include "caors/integration/math_identity.h"

caors::guid peer_guid() noexcept { return caors::identity::declared_type_guid<glm::vec3>(); }
