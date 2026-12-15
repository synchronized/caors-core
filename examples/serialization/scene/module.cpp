// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "module.h"

#include "caors/serialization/native.h"

namespace {
struct player {
  int score{};
};
#if defined(CAORS_SCENE_MODULE)
struct module_lifetime {
  bool* unloaded{};
  ~module_lifetime() {
    if (unloaded)
      *unloaded = true;
  }
} lifetime;
#endif
} // namespace

bool register_scene(caors::meta::registry_builder& builder, bool* unloaded) {
#if defined(CAORS_SCENE_MODULE)
  lifetime.unloaded = unloaded;
#else
  (void)unloaded;
#endif
  using namespace caors::serialization;
  return builder.type<player>(caors::stable_type_id{scene_player_guid}, "game.player")
      .metadata(record{record_policy::all, 2})
      .property<&player::score>("score")
      .commit()
      .ok();
}
