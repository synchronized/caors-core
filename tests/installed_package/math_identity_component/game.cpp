// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_type_declaration.h"
#include "caors/math/transform.h"
#include "caors/platform/abi_config.h"

#include <cstddef>

using namespace caors;
stable_type_id peer_stable_id() noexcept;
static_assert(caors::declared_type_name<const math::vec3&>() == "caors.math.vec3");
static_assert(caors::declared_stable_type_id<math::vec3>() ==
              stable_type_id::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"));
static_assert(caors::declared_stable_type_id<math::dvec3>() !=
              caors::declared_stable_type_id<math::vec3>());
static_assert(caors::declared_type_name<math::iaabb>() == "caors.math.iaabb");

extern "C" bool peer_matches(const std::uint32_t*, std::size_t, int, int) noexcept;
mat4 peer_matrix(const transform&) noexcept;
static_assert(offsetof(transform, translation) == 0 && offsetof(transform, rotation) == 12 &&
              offsetof(transform, scale) == 28 && alignof(transform) == alignof(float));

int main() {
  const auto& config = caors::abi_configuration;
  if (!peer_matches(config.data(), config.size(), GLM_VERSION, GLM_CONFIG_CLIP_CONTROL) ||
      peer_matches(config.data(), config.size() - 1, GLM_VERSION, GLM_CONFIG_CLIP_CONTROL) ||
      peer_matches(config.data(), config.size(), GLM_VERSION, GLM_CLIP_CONTROL_LH_ZO))
    return 1;
  if (peer_stable_id() != caors::declared_stable_type_id<math::vec3>())
    return 2;
  const transform local{{4, 5, 6}, {0, 0, 0, 1}, {2, 3, 4}};
  const auto matrix = peer_matrix(local);
  if (matrix * vec4{1, 2, 3, 1} != vec4{2, -1, 18, 1})
    return 3;
  const auto inverse = math::try_inverse_affine(matrix);
  const auto restored = math::try_decompose_trs(matrix);
  if (!inverse || !restored || !math::rotation_equivalent(restored->rotation, local.rotation) ||
      !math::nearly_equal(*inverse * matrix, mat4{1}) ||
      !math::nearly_equal(math::to_matrix(*restored), matrix))
    return 4;
  auto shear = matrix;
  shear[1][0] = 1;
  return math::try_decompose_trs(shear) ? 5 : 0;
}
