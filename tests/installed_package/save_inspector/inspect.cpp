// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"
#include "caors/serialization/record_migration.h"

#include "caors/data/builder.h"
#include "caors/serialization/yaml/document.h"

#include <array>
#include <cstdint>

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "离线存档组件向调用方传播了 GLM 设置"
#endif

int main() {
  using namespace caors;
  namespace ser = serialization;
  constexpr auto id = guid::literal("59146620-7757-4a24-b138-ebe821fdaa73");
  // 只链接格式与契约组件，从独立快照恢复引用语义。
  const ser::schema_reference ref{
      stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"),
      stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b")};
  const auto schema = ser::data_schema::build(std::array<ser::schema_node, 1>{ref}).value();
  const auto text = ser::json::encode(ser::encode_schema(schema).value()).value();
  const auto contract = ser::decode_schema(ser::json::decode(text).value()).value();
  const auto hits = contract.scan_references(caors::value{id});
  if (!hits || hits->size() != 1 || hits->front().id != id || hits->front().declaration != ref ||
      !hits->front().location.path.empty())
    return 1;

  const std::array<ser::schema_node, 2> v1{ser::schema_record{id, 1, {{"points", 1, true}}},
                                           caors::value_kind::int64};
  const std::array<ser::schema_node, 2> v2{ser::schema_record{id, 2, {{"score", 1, true}}},
                                           caors::value_kind::int64};

  const auto old_schema = ser::data_schema::build(v1);
  const auto new_schema = ser::data_schema::build(v2);
  if (!old_schema || !new_schema)
    return 1;
  const std::array snapshots{*old_schema, *new_schema};
  const std::array revisions{ser::record_revision{id, 1, 2, {{"points", "score"}}}};
  const auto migration = ser::record_migration::build(snapshots, revisions);
  const auto source = ser::json::decode(*old_schema, R"({"points":73})");
  if (!migration || !source)
    return 1;

  const auto upgraded = migration->migrate(*source);
  if (!upgraded || !new_schema->validate(*upgraded))
    return 1;
  const auto* score = upgraded->find_field("score");
  if (!score || score->content != caors::value{std::int64_t{73}} || upgraded->find_field("points"))
    return 1;
  auto doc = ser::yaml::decode_document(*new_schema, "score: 73 # points\n");
  if (!doc || doc->root() != *upgraded)
    return 1;
  auto saved = ser::yaml::encode(*new_schema, *doc);
  if (!saved || saved->find("# points") == caors::string::npos)
    return 1;
  sequence_builder builder{sequence_mode::positional};
  if (!builder.append({{}, doc->root()}))
    return 1;
  auto sequence = std::move(builder).build();
  if (!sequence)
    return 1;
  auto block = ser::yaml::encode_block(*sequence);
  if (!block)
    return 1;
  auto roundtrip = ser::yaml::decode(*block);
  if (!roundtrip || *roundtrip != *sequence ||
      roundtrip->as_sequence()->mode() != sequence_mode::positional)
    return 1;
  const auto packed = ser::messagepack::encode(*new_schema, *upgraded);
  if (!packed)
    return 1;
  const auto restored = ser::messagepack::decode(*new_schema, packed->view());
  return restored && *restored == *upgraded ? 0 : 1;
}
