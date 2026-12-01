// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_object_ptr_graph_roundtrips_object_pointer_graphs_through_persistent_guids_test.cpp

#include "caors/serialization/error.h"
#include "serialization_object_ptr_graph_test_support.h"
#include "target_table.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::object_ptr_graph;

TEST_CASE("serialization - roundtrips object pointer graphs through persistent guids",
          "[serialization]") {
  require_object_ptr_graph_metadata();

  const caors::object_guid primary_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x1c, 0x04, 0x1d, 0x36, 0x9e, 0x5e, 0x45, 0xe8, 0x93, 0x5c, 0x27,
                              0x28, 0x81, 0x41, 0x59, 0x44})};
  const caors::object_guid secondary_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x94, 0xa3, 0xf6, 0x77, 0xa9, 0x83, 0x4b, 0x1d, 0x81, 0x1f, 0x76,
                              0x8f, 0x5f, 0x73, 0x58, 0x0e})};
  const std::string primary_guid_text = primary_guid.string();
  const std::string secondary_guid_text = secondary_guid.string();

  persistent_target_table targets;
  object_ptr_target* primary = &targets[primary_guid];
  object_ptr_target* secondary = &targets[secondary_guid];

  const auto resolver = target_resolver(targets);
  caors::serialization::context context{};
  context.resolvers.external_refs.resolver = &resolver;

  object_ptr_graph_actor graph{};
  graph.primary.reset(primary);
  graph.secondary.reset(secondary);
  graph.related.push_back(caors::object_ptr<object_ptr_target>{secondary});
  graph.related.push_back(caors::object_ptr<object_ptr_target>{});
  graph.related.push_back(caors::object_ptr<object_ptr_target>{primary});

  const caors::serialization::serialization_text_result json = caors::to_json(context, graph);
  REQUIRE(json.succeeded());
  const std::string expected_json = "{\"primary\":\"" + primary_guid_text + "\",\"secondary\":\"" +
                                    secondary_guid_text + "\",\"related\":[\"" +
                                    secondary_guid_text + "\",null,\"" + primary_guid_text + "\"]}";
  CHECK(std::string_view{json->data(), json->size()} == std::string_view{expected_json});

  object_ptr_graph_actor decoded{};
  const caors::error result = caors::read_json_from(context, decoded, expected_json);
  REQUIRE(result.succeeded());
  CHECK(decoded.primary.get() == primary);
  CHECK(decoded.secondary.get() == secondary);
  REQUIRE(decoded.related.size() == 3);
  CHECK(decoded.related[0].get() == secondary);
  CHECK(decoded.related[1].get() == nullptr);
  CHECK(decoded.related[2].get() == decoded.primary.get());

  REQUIRE(targets.erase(secondary_guid) == 1);

  object_ptr_graph_actor missing{};
  const caors::error missing_result = caors::read_json_from(context, missing, json.value());
  CHECK(missing_result.failed());
  CHECK(missing_result == caors::serialization::errc::not_found);
}

// 原测试文件：serialization_object_ptr_graph_roundtrips_object_pointer_graphs_through_runtime_ids_test.cpp

#include "serialization_object_ptr_graph_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::object_ptr_graph;

TEST_CASE("serialization - roundtrips object pointer graphs through runtime ids",
          "[serialization]") {
  require_object_ptr_graph_metadata();

  runtime_target_table targets;
  const caors::object_id primary_id{17};
  auto* primary = &targets[primary_id];
  const caors::object_id secondary_id{29};
  auto* secondary = &targets[secondary_id];
  const auto resolver = target_resolver(targets);
  caors::serialization::context context{};
  context.resolvers.external_refs.resolver = &resolver;

  object_ptr_graph_actor graph{};
  graph.primary.reset(primary);
  graph.secondary.reset(secondary);
  graph.related.push_back(caors::object_ptr<object_ptr_target>{primary});
  graph.related.push_back(caors::object_ptr<object_ptr_target>{secondary});
  graph.related.push_back(caors::object_ptr<object_ptr_target>{primary});
  graph.related.push_back(caors::object_ptr<object_ptr_target>{});

  const caors::serialization::serialization_text_result json = caors::to_json(context, graph);
  REQUIRE(json.succeeded());
  constexpr std::string_view expected_json = R"({"primary":17,"secondary":29,"related":[17,29,17,0]})";
  CHECK(std::string_view{json->data(), json->size()} == std::string_view{expected_json});

  object_ptr_graph_actor decoded{};
  const caors::error result = caors::read_json_from(context, decoded, expected_json);
  REQUIRE(result.succeeded());
  CHECK(decoded.primary.get() == primary);
  CHECK(decoded.secondary.get() == secondary);
  REQUIRE(decoded.related.size() == 4);
  CHECK(decoded.related[0].get() == primary);
  CHECK(decoded.related[1].get() == secondary);
  CHECK(decoded.related[2].get() == decoded.primary.get());
  CHECK(decoded.related[3].get() == nullptr);

  REQUIRE(targets.erase(secondary_id) == 1);

  object_ptr_graph_actor missing{};
  const caors::error missing_result = caors::read_json_from(context, missing, json.value());
  CHECK(missing_result.failed());
  CHECK(missing_result == caors::serialization::errc::not_found);
}
