// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/error.h"
#include "serialization_test_support.h"

#include <string_view>

namespace caors::tests::serialization::polymorphic_object {

class actor : public caors::object_base<actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.serialization.poly.actor";
  static constexpr caors::type_guid static_type_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x65, 0xa4, 0x1f, 0x25, 0xf8, 0xe1, 0x40, 0xd7, 0x8a, 0x89, 0xf2,
                              0x37, 0x8d, 0xe5, 0x10, 0x01})};
};

struct player_prefix {
  virtual ~player_prefix() = default;
  int marker = 93;
};

class player : public player_prefix, public caors::object_base<player, actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.serialization.poly.player";
  static constexpr caors::type_guid static_type_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x65, 0xa4, 0x1f, 0x25, 0xf8, 0xe1, 0x40, 0xd7, 0x8a, 0x89, 0xf2,
                              0x37, 0x8d, 0xe5, 0x10, 0x02})};

  int level = 0;
  caors::string name{};
};

class enemy : public caors::object_base<enemy> {
public:
  static constexpr std::string_view object_type_name = "caors.test.serialization.poly.enemy";
  static constexpr caors::type_guid static_type_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x65, 0xa4, 0x1f, 0x25, 0xf8, 0xe1, 0x40, 0xd7, 0x8a, 0x89, 0xf2,
                              0x37, 0x8d, 0xe5, 0x10, 0x03})};

  int danger = 0;
};

[[nodiscard]] inline bool object_result_ok(caors::error result) noexcept {
  return result.succeeded() || result == caors::meta::registration_errc::duplicate_id;
}

inline void require_metadata() {
  REQUIRE(object_result_ok(caors::registration::type_<actor>().serialization().commit()));
  REQUIRE(object_result_ok(caors::registration::type_<player>()
                               .parent<actor>()
                               .meta()
                               .property("level", &player::level)
                               .property("name", &player::name)
                               .serialization()
                               .commit()));
  REQUIRE(object_result_ok(caors::registration::type_<enemy>()
                               .meta()
                               .property("danger", &enemy::danger)
                               .serialization()
                               .commit()));
}

} // namespace caors::tests::serialization::polymorphic_object
