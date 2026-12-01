// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/error.h"
#include "serialization_test_support.h"

#include <memory>
#include <string_view>

namespace caors::tests::serialization::polymorphic_value_wrapper {

class polymorphic_value_actor {
public:
  virtual ~polymorphic_value_actor() = default;
};

class polymorphic_value_player : public polymorphic_value_actor {
public:
  int level = 0;
  caors::string name{};
};

class polymorphic_value_enemy {
public:
  int danger = 0;
};

struct polymorphic_value_holder {
  std::unique_ptr<polymorphic_value_actor> owner{};
  std::shared_ptr<polymorphic_value_actor> shared{};
};

constexpr caors::type_guid actor_guid{caors::guid::from_bytes(
    caors::guid::byte_array{0x0f, 0xc2, 0x7d, 0x83, 0x34, 0x4a, 0x42, 0x58, 0x90, 0x9d, 0xf9, 0x0e,
                            0x5c, 0xb7, 0x20, 0x01})};

constexpr caors::type_guid player_guid{caors::guid::from_bytes(
    caors::guid::byte_array{0x0f, 0xc2, 0x7d, 0x83, 0x34, 0x4a, 0x42, 0x58, 0x90, 0x9d, 0xf9, 0x0e,
                            0x5c, 0xb7, 0x20, 0x02})};

constexpr caors::type_guid enemy_guid{caors::guid::from_bytes(
    caors::guid::byte_array{0x0f, 0xc2, 0x7d, 0x83, 0x34, 0x4a, 0x42, 0x58, 0x90, 0x9d, 0xf9, 0x0e,
                            0x5c, 0xb7, 0x20, 0x03})};

[[nodiscard]] inline bool type_result_ok(caors::error result) noexcept {
  return result.succeeded() || result == caors::meta::registration_errc::duplicate_id;
}

inline void require_polymorphic_value_metadata() {
  REQUIRE(type_result_ok(caors::registration::type_<polymorphic_value_actor>(
                             "caors.test.serialization.poly_value.actor")
                             .guid(actor_guid)
                             .serialization()
                             .commit()));
  REQUIRE(type_result_ok(caors::registration::type_<polymorphic_value_player>(
                             "caors.test.serialization.poly_value.player")
                             .guid(player_guid)
                             .parent<polymorphic_value_actor>()
                             .meta()
                             .property("level", &polymorphic_value_player::level)
                             .property("name", &polymorphic_value_player::name)
                             .serialization()
                             .commit()));
  REQUIRE(type_result_ok(caors::registration::type_<polymorphic_value_enemy>(
                             "caors.test.serialization.poly_value.enemy")
                             .guid(enemy_guid)
                             .meta()
                             .property("danger", &polymorphic_value_enemy::danger)
                             .serialization()
                             .commit()));
  REQUIRE(type_result_ok(caors::registration::type_<std::unique_ptr<polymorphic_value_actor>>(
                             "std.unique_ptr<caors.test.serialization.poly_value.actor>")
                             .commit()));
  REQUIRE(type_result_ok(caors::registration::type_<std::shared_ptr<polymorphic_value_actor>>(
                             "std.shared_ptr<caors.test.serialization.poly_value.actor>")
                             .commit()));
  REQUIRE(type_result_ok(caors::registration::type_<polymorphic_value_holder>(
                             "caors.test.serialization.poly_value.holder")
                             .meta()
                             .property("owner", &polymorphic_value_holder::owner)
                             .property("shared", &polymorphic_value_holder::shared)
                             .serialization()
                             .commit()));
}

} // namespace caors::tests::serialization::polymorphic_value_wrapper
