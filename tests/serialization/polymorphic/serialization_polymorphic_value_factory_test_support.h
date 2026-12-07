// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/error.h"
#include "serialization_test_support.h"

#include "caors/memory.h"

#include <memory>

namespace caors::tests::serialization::polymorphic_value_factory {

class polymorphic_factory_actor {
public:
  virtual ~polymorphic_factory_actor() = default;
};

class polymorphic_factory_player final : public polymorphic_factory_actor {
public:
  explicit polymorphic_factory_player(int initial_level, caors::memory::memory_resource* resource =
                                                             &caors::memory::default_resource())
      : level(initial_level), name(caors::memory::allocator<char>{resource}) {}

  bool set_name(std::string_view text) {
    if (text.empty())
      return false;
    name = text;
    return true;
  }

  int level = 0;
  caors::containers::string name{};
};

struct polymorphic_factory_holder {
  std::shared_ptr<polymorphic_factory_actor> shared{};
};

struct polymorphic_factory_unique_holder {
  caors::memory::unique_ptr<polymorphic_factory_actor> owner{};
};

constexpr auto factory_player_guid = caors::guid::from_bytes(
    caors::guid::byte_array{0x0f, 0xc2, 0x7d, 0x83, 0x34, 0x4a, 0x42, 0x58, 0x90, 0x9d, 0xf9, 0x0e,
                            0x5c, 0xb7, 0x21, 0x02});

} // namespace caors::tests::serialization::polymorphic_value_factory
