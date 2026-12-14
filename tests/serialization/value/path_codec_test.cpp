// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/path.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <limits>

namespace {
using namespace caors;
constexpr auto id = guid::literal("d151cbf0-d0cb-4980-b483-e17315afd37b");

TEST_CASE("持久路径通过自描述 JSON 和 MessagePack 保留严格键和逻辑字段名", "[data.path]") {
  const value_path path{property_step{caors::string{"a./\0b", 5}},
                        index_step{3},
                        identity_step{id},
                        key_step{value{1}},
                        key_step{value{1U}},
                        key_step{value::text("1").value()},
                        key_step{value{id}},
                        tagged_step{global_tag{id}},
                        tagged_step{scoped_tag{id, 0}}};
  auto document = encode_value_path(path);
  REQUIRE(document);
  auto json = serialization::json::encode(*document);
  auto binary = serialization::messagepack::encode(*document);
  REQUIRE(json);
  REQUIRE(binary);
  for (auto restored :
       {serialization::json::decode(*json), serialization::messagepack::decode(binary->view())}) {
    REQUIRE(restored);
    auto steps = decode_value_path(*restored);
    REQUIRE(steps);
    REQUIRE(steps->size() == path.size());
    CHECK(std::get<property_step>((*steps)[0]).name == std::get<property_step>(path[0]).name);
    CHECK(std::get<index_step>((*steps)[1]).index == 3);
    CHECK(std::get<identity_step>((*steps)[2]).identity == id);
    for (std::size_t i = 3; i < 7; ++i)
      CHECK(std::get<key_step>((*steps)[i]).key == std::get<key_step>(path[i]).key);
    CHECK(std::get<tagged_step>((*steps)[7]).tag == value_tag{global_tag{id}});
    CHECK(std::get<tagged_step>((*steps)[8]).tag == value_tag{scoped_tag{id, 0}});
    CHECK(encode_value_path(*steps).value() == *document);
  }
  CHECK(decode_value_path(encode_value_path({}).value())->empty());
}

TEST_CASE("持久路径拒绝非法步骤、额外载荷及未知格式", "[data.path]") {
  const value_path invalid{property_step{"ok"}, key_step{value{true}}};
  auto error = encode_value_path(invalid);
  REQUIRE_FALSE(error);
  CHECK(error.error().step == 1);
  CHECK(error.error().reason == path_errc::invalid_key);
  CHECK_FALSE(encode_value_path(value_path{identity_step{}}));
  CHECK_FALSE(encode_value_path(value_path{tagged_step{global_tag{}}}));
  CHECK_FALSE(encode_value_path(value_path{property_step{"\xff"}}));

  auto field = [](const char* name, value data) {
    return value::record({}, std::array{record_field{name, std::move(data)}}).value();
  };
  auto doc = [&](value bad) {
    const std::array elements{sequence_element{{}, field("index", value{0U})},
                              sequence_element{{}, std::move(bad)}};
    return field("caors.path.v1", value::sequence(sequence_mode::positional, elements).value());
  };
  for (auto malformed : {field("other", value{}), field("index", value{0}),
                         field("identity", value{guid{}}), field("key", value{false}),
                         field("tagged", value::tagged(global_tag{id}, value{1}).value()),
                         value::record({}, std::array{record_field{"index", value{0U}},
                                                      record_field{"extra", value{}}})
                             .value()}) {
    auto result = decode_value_path(doc(malformed));
    REQUIRE_FALSE(result);
    CHECK(result.error().step == 1);
  }
  auto empty = value::sequence(sequence_mode::positional, {}).value();
  CHECK_FALSE(decode_value_path(field("caors.path.v2", empty)));
  if constexpr (sizeof(std::size_t) < sizeof(std::uint64_t))
    CHECK_FALSE(
        decode_value_path(doc(field("index", value{(std::numeric_limits<std::uint64_t>::max)()}))));
}
} // namespace
