// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_declaration.h"
#include "caors/integration/math_type_declaration.h"
#include "caors/math/transform.h"
#include "caors/platform/abi_config.h"

caors::stable_type_id peer_stable_id() noexcept {
  return caors::declared_stable_type_id<glm::vec3>();
}

extern "C" bool peer_matches(const std::uint32_t* words, std::size_t count, int glm_version,
                             int clip_control) noexcept {
  const auto& own = caors::abi_configuration;
  if (count != own.size() || glm_version != GLM_VERSION || clip_control != GLM_CONFIG_CLIP_CONTROL)
    return false;
  for (std::size_t i = 0; i < count; ++i)
    if (words[i] != own[i])
      return false;
  return true;
}

caors::mat4 peer_matrix(const caors::transform& local) noexcept {
  return caors::math::to_matrix(local);
}
