// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/error.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>

namespace {

struct actor {};

caors::error register_actor(caors::meta::registry_builder& registry) {
  return registry.type<actor>("game.actor").commit();
}

} // namespace

TEST_CASE("宿主显式登记到指定注册表并直接收到登记错误", "[registration]") {
  using caors::meta::registration_errc;
  caors::meta::registry_builder game_builder;
  caors::meta::registry_builder editor_builder;

  REQUIRE(register_actor(game_builder).ok());
  CHECK(register_actor(game_builder) == registration_errc::duplicate_id);
  const auto game_owner = game_builder.build().value();
  const auto& game = *game_owner;
  CHECK(game.find_type<actor>());
  const auto editor_owner = editor_builder.build().value();
  const auto& editor = *editor_owner;
  CHECK_FALSE(editor.find_type<actor>());

  REQUIRE(editor.frozen());
  CHECK(register_actor(editor_builder) == registration_errc::invalid_argument);
  CHECK_FALSE(editor.find_type<actor>());
}
