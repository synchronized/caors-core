// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/owned_object.h"
#include "caors/memory/tracking.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_io.h"

#include <iostream>

namespace {
struct actor {
  virtual ~actor() = default;
};
struct player final : actor {
  int level{};
};
struct scene {
  caors::core::owned_object<actor> owner;
};
} // namespace

int main() {
  using namespace caors;
  namespace ser = serialization;
  constexpr auto player_id = guid::literal("3a951332-7927-4934-8fd8-4f8a94374002");
  constexpr auto scene_id = guid::literal("3a951332-7927-4934-8fd8-4f8a94374003");
  meta::registry_builder types;
  if (types.type<player>(player_id)
          .polymorphic_as<actor>()
          .metadata(ser::record{ser::record_policy::all, 1})
          .property<&player::level>("level")
          .commit() ||
      types.type<scene>(scene_id)
          .metadata(ser::record{ser::record_policy::all, 1})
          .property<&scene::owner>("owner")
          .commit())
    return 1;
  auto registry = types.build();
  if (!registry)
    return 1;
  auto type = registry->resolve<scene>();
  ser::plan_set_builder plans{*registry};
  if (plans.add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into))
    return 1;
  auto frozen = plans.build();
  if (!frozen)
    return 1;
  auto plan = frozen->find(type).value();

  scene source{core::make_owned_as<actor, player>()};
  static_cast<player&>(*source.owner).level = 12;
  auto json = ser::to_json(plan, meta::make_any_ref(type, source).as_const());
  if (!json)
    return 1;
  tracking_resource tracking(&get_system_memory_resource());
  scene restored;
  if (!ser::read_json_from(plan, meta::make_any_ref(type, restored), *json,
                           {.result_resource = &tracking}))
    return 1;
  const auto* actual = dynamic_cast<const player*>(restored.owner.get());
  if (!actual || actual->level != 12)
    return 1;
  std::cout << *json << "\n恢复的玩家等级 " << actual->level << '\n';
  restored.owner.reset();
  return tracking.statistics().bytes_in_use == 0 ? 0 : 1;
}
