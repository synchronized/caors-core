// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_declaration_traits.h"

namespace game {
struct player {};
}

template <> struct caors::type_declaration_traits<game::player> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("2148d12b-9da2-4582-967a-5703297b465c"),
      .name = "game.player"};
};
