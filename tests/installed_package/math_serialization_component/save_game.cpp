// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_serialization.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

int main() {
  using namespace caors;
  namespace ser = serialization;

  meta::registry_builder types;
  if (integration::register_math_records(types).failed())
    return 1;
  const auto registry = types.build();
  if (!registry)
    return 1;
  const auto type = registry->resolve<transform>();
  ser::plan_set_builder plans{*registry};
  if (plans.add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into).failed())
    return 1;
  const auto frozen = plans.build();
  if (!frozen)
    return 1;
  const auto plan = frozen->find(type);
  if (!plan)
    return 1;

  const transform saved{{3, -5, 7}, {0.5F, -0.5F, 0.5F, 0.5F}, {-2, 3, 4}};
  const auto json = ser::json::encode(*plan, saved);
  const auto packed = ser::messagepack::encode(*plan, saved);
  if (!json || !packed)
    return 1;

  const auto translation = type.find_property("translation");
  const auto check_and_edit = [&](transform& loaded) {
    if (loaded.translation != saved.translation || loaded.rotation != saved.rotation ||
        loaded.scale != saved.scale)
      return false;
    const vec3 target{7, 8, 9};
    const auto instance = meta::make_any_ref(type, loaded);
    return translation.try_set(instance, target) && loaded.translation == target;
  };
  transform from_json{}, from_packed{};
  return ser::json::restore_into(*plan, from_json, *json) && check_and_edit(from_json) &&
                 ser::messagepack::restore_into(*plan, from_packed, packed->view()) &&
                 check_and_edit(from_packed)
             ? 0
             : 1;
}
