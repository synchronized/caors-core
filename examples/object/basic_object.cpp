// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/capability_facade.h"
#include "caors/meta/value/any.h"
#include "caors/object.h"
#include "caors/registration.h"

#include <iostream>
#include <string_view>

class actor : public caors::object_base<actor> {
public:
  static constexpr std::string_view object_type_name = "example.actor";
};

class player : public caors::object_base<player, actor> {
public:
  static constexpr std::string_view object_type_name = "example.player";
};

int main() {
  caors::meta::registry registry;
  caors::meta::context context{registry};
  if (caors::registration::type_<actor>(context, actor::object_type_name).commit() ||
      caors::registration::type_<player>(context, player::object_type_name)
          .parent<actor>()
          .meta()
          .factory()
          .commit()) {
    return 1;
  }

  auto type = registry.find_type(player::object_type_name);
  auto owner = type.get_capability<caors::meta::factory_capability>().construct();
  auto* instance = static_cast<actor*>(
      registry.upcast(type.id(), actor::static_type_id(), owner.mutable_data()));
  if (instance == nullptr) {
    return 1;
  }
  std::cout << "object id: " << instance->id().value() << '\n';
  std::cout << "type name: " << instance->type_name() << '\n';
  return 0;
}
