// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_declaration.h"

namespace game {
struct player {};
}

template <> struct caors::type_name_traits<game::player> {
  static constexpr std::string_view value = "game.player";
};

template <> struct caors::stable_type_id_traits<game::player> {
  static constexpr auto value = caors::stable_type_id::literal("2148d12b-9da2-4582-967a-5703297b465c");
};

static_assert(caors::declared_type_name<const game::player&>() == "game.player");
static_assert(!caors::declared_type_guid<const game::player&>().is_nil());

using caors::declared_stable_type_id;
using caors::stable_type_id;

constexpr auto player_id = declared_stable_type_id<game::player>();
static_assert(player_id == declared_stable_type_id<const volatile game::player&>());
static_assert(player_id == declared_stable_type_id<game::player&&>());
static_assert(declared_stable_type_id<game::player*>() == stable_type_id::nil());
static_assert(!declared_stable_type_id<int>());
static_assert(stable_type_id::parse("2148d12b-9da2-4582-967a-5703297b465c") == player_id);
static_assert(!stable_type_id::parse("invalid"));
static_assert(stable_type_id::parse("00000000-0000-0000-0000-000000000000") == stable_type_id{});
static_assert(sizeof(stable_type_id) == sizeof(caors::guid));
static_assert(std::is_trivially_copyable_v<stable_type_id>);
static_assert(!std::is_convertible_v<caors::guid, stable_type_id>);
static_assert(!std::is_convertible_v<stable_type_id, caors::guid>);

int main() {}
