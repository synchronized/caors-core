// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_meta.h"

int main() {
  using namespace caors;
  meta::registry_builder builder;
  if (integration::register_math_types(builder).failed())
    return 1;
  const auto registry = builder.build();
  if (!registry)
    return 1;

  const auto vector = registry->resolve<math::vec3>();
  const auto x = vector.find_property("x");
  math::vec3 position{1, 2, 3};
  const auto object = meta::make_any_ref(vector, position);
  if (!x || x.try_get<float>(object) != 1.0F || !x.try_set(object, 4.0F) || position.x != 4.0F)
    return 1;

  const auto local = registry->resolve<transform>();
  return local.find_property("translation") && local.find_property("rotation") &&
                 local.find_property("scale")
             ? 0
             : 1;
}
