// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/registration.h"
#include "caors/serialization.h"
#include "caors/serialization/error.h"

#include <iostream>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace {

struct player {
  int score;
};

struct party_slot {
  std::optional<caors::guid> leader{};
};

using roster = std::unordered_map<caors::guid, player, caors::guid_hash>;

// 存档只保存身份，由读取该存档的宿主决定对象是否仍然存在。
caors::result<const player*> resolve(const roster& players, const party_slot& slot) {
  if (!slot.leader || !*slot.leader) {
    return caors::ok(static_cast<const player*>(nullptr));
  }
  const auto found = players.find(*slot.leader);
  if (found == players.end()) {
    return caors::fail<const player*>({caors::serialization::errc::not_found});
  }
  return caors::ok(&found->second);
}

} // namespace

int main() {
  if (caors::registration::type_<party_slot>("example.party_slot")
          .meta()
          .property("leader", &party_slot::leader)
          .serialization()
          .commit()) {
    return 1;
  }

  constexpr std::string_view saved = R"({"leader":"6013549d-91f7-409b-b92e-103df42c0c6a"})";
  const auto id = caors::guid::parse("6013549d-91f7-409b-b92e-103df42c0c6a");
  roster players;
  if (!id) {
    return 1;
  }
  const auto [entry, inserted] = players.emplace(*id, player{42});
  party_slot decoded{};
  if (!inserted || caors::read_json_from(decoded, saved)) {
    return 1;
  }

  const auto leader = resolve(players, decoded);
  const auto encoded = caors::to_json(decoded);
  if (!leader || *leader != &entry->second || !encoded || std::string_view{*encoded} != saved) {
    return 1;
  }
  std::cout << "serialized slot: " << *encoded << '\n';
  std::cout << "leader score: " << (*leader)->score << '\n';

  players.erase(entry);
  const auto missing = resolve(players, decoded);
  if (missing || missing.error() != caors::serialization::errc::not_found) {
    return 1;
  }
  if (caors::read_json_from(decoded, R"({"leader":null})")) {
    return 1;
  }
  const auto empty = resolve(players, decoded);
  return empty && *empty == nullptr ? 0 : 1;
}
