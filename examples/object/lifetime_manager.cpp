// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/object/registration.h"
#include "caors/object.h"

#include <iostream>
#include <string_view>

class managed_actor : public caors::object_base<managed_actor> {
public:
  static constexpr std::string_view object_type_name = "example.managed_actor";
};

class managed_player : public caors::object_base<managed_player, managed_actor> {
public:
  static constexpr std::string_view object_type_name = "example.managed_player";
};

int main() {
  if (caors::objects::object_type<managed_actor>().commit()) {
    return 1;
  }

  if (caors::objects::object_type<managed_player>().commit()) {
    return 1;
  }

  caors::objects::manager manager;
  managed_player* player = manager.create<managed_player>();
  if (player == nullptr) {
    return 1;
  }

  const caors::objects::typed_handle<managed_player> typed =
      manager.handle_of<managed_player>(player->id());
  if (!typed) {
    return 1;
  }

  const auto id = player->id();
  std::cout << "managed object id: " << id.value() << '\n';
  std::cout << "typed handle alive: " << (manager.find(typed) != nullptr) << '\n';

  if (manager.find(typed) != player || !manager.destroy(id)) {
    return 1;
  }
  std::cout << "typed handle alive after destroy: " << (manager.find(typed) != nullptr) << '\n';

  return manager.find(typed) == nullptr ? 0 : 1;
}
