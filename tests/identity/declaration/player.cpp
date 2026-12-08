// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_declaration.h"

namespace game {
struct player {};
}

template <> struct caors::identity::type_name_traits<game::player> {
  static constexpr std::string_view value = "game.player";
};

template <> struct caors::identity::type_guid_traits<game::player> {
  static constexpr auto value = caors::guid::literal("2148d12b-9da2-4582-967a-5703297b465c");
};

static_assert(caors::identity::declared_type_name<const game::player&>() == "game.player");
static_assert(!caors::identity::declared_type_guid<const game::player&>().is_nil());

int main() {}
