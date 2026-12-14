// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/cap/codec/stable_type_id.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/plan_set.h"

#include <fstream>
#include <optional>
#include <string>

namespace {
namespace ser = caors::serialization;
namespace meta = caors::meta;
using id_type = meta::stable_type_id;
struct actor {};
constexpr id_type identity{caors::guid::literal("78618fa3-3339-46df-a002-93245574c021")};

std::optional<ser::data_schema> process(bool writing) {
  meta::registry_builder types, foreign;
  if (types.stable_type<actor>(identity, writing ? "old_actor" : "renamed_actor")
          .commit()
          .failed() ||
      types.extend<id_type>().capability(ser::cap::codec::of<id_type>()).commit().failed() ||
      foreign.stable_type<actor>(identity).commit().failed())
    return {};
  auto registry = types.build();
  auto other = foreign.build();
  if (!registry || !other)
    return {};
  ser::plan_set_builder builder{*registry};
  if (builder.add_root<id_type>(ser::plan_operation::capture | ser::plan_operation::restore_into)
          .failed())
    return {};
  auto plans = builder.build();
  if (!plans || plans->find(registry->resolve<actor>()) || plans->find(other->resolve<id_type>()))
    return {};
  auto root = plans->find(registry->resolve<id_type>());
  if (!root)
    return {};
  constexpr auto file = "caors-type-id.json";
  if (writing) {
    auto text = ser::json::encode(*root, identity);
    if (!text)
      return {};
    std::ofstream out(file, std::ios::binary);
    out << *text;
    out.close();
    if (!out)
      return {};
  } else {
    std::ifstream in(file, std::ios::binary);
    std::string text;
    id_type id;
    if (!std::getline(in, text) || !ser::json::restore_into(*root, id, text) || id != identity)
      return {};
    auto type = registry->resolve(id);
    if (!type || !registry->owns(type) || other->owns(type) || type.stable_id() != id)
      return {};
  }
  auto schema = root->export_schema();
  if (!schema)
    return {};
  return *schema;
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2)
    return 1;
  auto detached = process(std::string_view{argv[1]} == "write");
  // 计划集与两个注册代都已离开作用域。
  if (!detached || !detached->validate(caors::value{identity.value()}))
    return 1;
  return detached->validate(caors::value{42}) ? 1 : 0;
}
