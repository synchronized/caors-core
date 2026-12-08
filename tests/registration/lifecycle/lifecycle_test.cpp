// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/error.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>

namespace {

struct actor {};

caors::error register_actor(caors::meta::registry& registry) {
  return caors::meta::registration::type_<actor>(registry, "game.actor").commit();
}

} // namespace

TEST_CASE("宿主显式登记到指定注册表并直接收到登记错误", "[registration]") {
  using caors::meta::registration_errc;
  caors::meta::registry game;
  caors::meta::registry editor;

  REQUIRE(register_actor(game).succeeded());
  CHECK(game.find_type<actor>());
  CHECK_FALSE(editor.find_type<actor>());
  CHECK(register_actor(game) == registration_errc::duplicate_id);

  REQUIRE(editor.freeze().succeeded());
  CHECK(register_actor(editor) == registration_errc::frozen);
  CHECK_FALSE(editor.find_type<actor>());
}
