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
  caors::containers::string name{};
};

constexpr auto player_guid = caors::guid::from_bytes(
    caors::guid::byte_array{0x0f, 0xc2, 0x7d, 0x83, 0x34, 0x4a, 0x42, 0x58, 0x90, 0x9d, 0xf9, 0x0e,
                            0x5c, 0xb7, 0x20, 0x02});

} // namespace caors::tests::serialization::polymorphic_value_wrapper
