// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/object.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <limits>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace caors::tests::object {

class runtime_actor : public caors::object_base<runtime_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.runtime_actor";
};

class runtime_player : public caors::object_base<runtime_player, runtime_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.runtime_player";
};

class guid_owner_actor : public caors::object_base<guid_owner_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.guid_owner_actor";
  static constexpr caors::type_guid static_type_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0xf8, 0x23, 0x42, 0x4e, 0xc4, 0x3b, 0x4a, 0xe2, 0x9a, 0x8e, 0x55,
                              0xc7, 0xe4, 0xf8, 0x3a, 0x11})};
};

class duplicate_guid_player : public caors::object_base<duplicate_guid_player> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.duplicate_guid_player";
  static constexpr caors::type_guid static_type_guid = guid_owner_actor::static_type_guid;
};

class relation_actor : public caors::object_base<relation_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.relation_actor";
};

class relation_player : public caors::object_base<relation_player, relation_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.relation_player";
};

class direct_non_default_object : public caors::object_base<direct_non_default_object> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.direct_non_default";

  explicit direct_non_default_object(int value) : value(value) {}

  int value = 0;
};

class delayed_destroy_actor : public caors::object_base<delayed_destroy_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.delayed_destroy_actor";

  ~delayed_destroy_actor() override { ++destroyed_count; }

  int value = 0;
  inline static int destroyed_count = 0;
};

class counted_actor : public caors::object_base<counted_actor>, public caors::objects::ref_counted {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.counted_actor";

  explicit counted_actor(int value = 0) : value(value) {}

  ~counted_actor() override { ++destroyed_count; }

  int value = 0;
  inline static int destroyed_count = 0;
};

class counted_player : public caors::object_base<counted_player, counted_actor> {
public:
  static constexpr std::string_view object_type_name = "caors.test.object.counted_player";

  ~counted_player() override { ++destroyed_count; }

  inline static int destroyed_count = 0;
};

} // namespace caors::tests::object
