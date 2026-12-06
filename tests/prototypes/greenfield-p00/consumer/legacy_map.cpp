// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/serialization/json/value.h>
#include <caors/serialization/messagepack/value.h>

#include <array>
#include <cstdio>

int main() {
  using caors::core::map_entry;
  using caors::core::value;
  namespace json = caors::serialization::json;
  namespace mp = caors::serialization::messagepack;
  const std::array entries{map_entry{value{true}, value{11}}, map_entry{value{1}, value{22}},
                           map_entry{value{std::string_view{"true"}}, value{33}}};
  const auto original = value::map(entries);
  if (!original || original->as_map()->entries.size() != entries.size())
    return 1;
  const auto text = json::encode(*original);
  const auto bytes = mp::encode(*original);
  if (!text || !bytes)
    return 2;
  const auto from_json = json::decode(*text);
  const auto from_mp = mp::decode(bytes->view());
  std::puts(text->c_str());
  return from_json && from_mp && *from_json == *original && *from_mp == *original ? 0 : 3;
}
