// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/path.h"

#include <array>
#include <catch2/catch_all.hpp>

TEST_CASE("路径按字段、身份、键和完整分支替换节点并保留原树", "[core]") {
  using namespace caors::data;
  constexpr auto id = caors::identity::guid::literal("d151cbf0-d0cb-4980-b483-e17315afd37b");
  const value_tag tag = scoped_tag{id, 0};
  auto branch = value::tagged(tag, value::text("before").value());
  REQUIRE(branch);
  std::array entries{map_entry{value{1U}, *branch}};
  auto map = value::map(entries);
  REQUIRE(map);
  std::array items{sequence_element{id, *map}};
  auto seq = value::sequence(sequence_mode::identified, items);
  REQUIRE(seq);
  std::array fields{record_field{"items", *seq},
                    record_field{"other", value::text("untouched").value()}};
  auto root = value::record(id, fields);
  REQUIRE(root);
  value_path path{property_step{"items"}, identity_step{id}, key_step{value{1U}}, tagged_step{tag}};
  auto edited = replace_path(*root, path, value::text("after").value());
  REQUIRE(edited);
  CHECK(*read_path(*edited, path) == value::text("after").value());
  CHECK(*read_path(*root, path) == value::text("before").value());
  CHECK(edited->as_record()->fields.back().content.as_string() ==
        root->as_record()->fields.back().content.as_string());
  path.back() = tagged_step{global_tag{id}};
  auto mismatch = replace_path(*root, path, value{});
  REQUIRE_FALSE(mismatch);
  CHECK(mismatch.error().step == 3);
  CHECK(mismatch.error().reason == path_errc::tag_mismatch);
  path[1] = index_step{0};
  CHECK(read_path(*root, path).error().reason == path_errc::wrong_kind);
  CHECK(*replace_path(*root, {}, value{7}) == value{7});
}
