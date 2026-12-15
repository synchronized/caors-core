// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_serialization.h"
#include "caors/math.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include <iostream>

namespace {

struct camera_config {
  caors::math::vec3 position{0};
  caors::math::quat rotation{1, 0, 0, 0};
  caors::math::rect viewport{};
  caors::math::mat4 projection{0};
};

} // namespace

int main() {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  if (integration::register_math_records(types).failed() ||
      types
          .type<camera_config>(
              caors::stable_type_id::literal("e7ea1257-d020-423a-a88a-20670a5f11b2"))
          .metadata(ser::record{ser::record_policy::all, 1})
          .property<&camera_config::position>("position")
          .property<&camera_config::rotation>("rotation")
          .property<&camera_config::viewport>("viewport")
          .property<&camera_config::projection>("projection")
          .commit()
          .failed())
    return 1;
  auto registry = types.build();
  if (!registry)
    return 1;
  auto type = registry->resolve<camera_config>();
  ser::plan_set_builder plans{*registry};
  if (plans.add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into)
          .failed())
    return 1;
  auto frozen = plans.build();
  if (!frozen)
    return 1;
  auto plan = frozen->find(type).value();

  camera_config config{};
  config.position = {0.0F, 2.0F, 5.0F};
  config.rotation = caors::math::quat{1, 0, 0, 0};
  config.viewport = {{0.0F, 0.0F}, {1280.0F, 720.0F}};
  config.projection =
      caors::math::perspective_rh_zo(caors::math::radians(60.0F), 16.0F / 9.0F, 0.1F, 100.0F);

  auto text = ser::json::encode(plan, config);
  if (!text)
    return 1;
  std::cout << *text << '\n';

  camera_config decoded{};
  if (!ser::json::restore_into(plan, decoded, *text) || decoded.position != config.position ||
      decoded.rotation != config.rotation || decoded.viewport != config.viewport ||
      decoded.projection != config.projection)
    return 1;
  std::cout << "decoded_position=(" << decoded.position.x << ", " << decoded.position.y << ", "
            << decoded.position.z << ")\n";
  return 0;
}
