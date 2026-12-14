// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/patch.h"
#include "caors/memory/memory_tag.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"

#include <algorithm>
#include <array>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = serialization;

caors::value nested_record(std::size_t depth) {
  caors::value root{7};
  for (std::size_t level = 1; level < depth; ++level) {
    root = caors::value::record({}, std::array{caors::record_field{"child", root}}).value();
  }
  return root;
}

TEST_CASE("记录树按每次调用的深度预算读写两种自描述格式", "[serialization][value-depth]") {
  for (const std::size_t depth : {64U, 65U, 256U}) {
    CAPTURE(depth);
    const auto root = nested_record(depth);
    const ser::value_format_limits exact{.max_depth = depth};
    const auto text = ser::json::encode(root, exact);
    const auto bytes = ser::messagepack::encode(root, exact);
    REQUIRE(text);
    REQUIRE(bytes);
    const caors::value_path path(depth - 1, caors::property_step{"child"});
    for (const auto limits :
         {ser::value_format_limits{}, exact, ser::value_format_limits{.max_depth = depth - 1},
          ser::value_format_limits{.max_depth = 257}}) {
      CAPTURE(limits.max_depth);
      const auto json_out = ser::json::encode(root, limits);
      const auto mp_out = ser::messagepack::encode(root, limits);
      const auto json_in = ser::json::decode(*text, limits);
      const auto mp_in = ser::messagepack::decode(bytes->view(), limits);
      if (limits.max_depth >= depth && limits.max_depth <= 256) {
        REQUIRE(json_out);
        REQUIRE(mp_out);
        REQUIRE(json_in);
        REQUIRE(mp_in);
        REQUIRE(caors::read_path(*json_in, path).value() == caors::value{7});
        REQUIRE(caors::read_path(*mp_in, path).value() == caors::value{7});
      } else {
        const auto cause =
            limits.max_depth > 256 ? ser::errc::invalid_argument : ser::errc::recursion_limit;
        REQUIRE_FALSE(json_out);
        REQUIRE_FALSE(mp_out);
        REQUIRE_FALSE(json_in);
        REQUIRE_FALSE(mp_in);
        CHECK(json_out.error() == cause);
        CHECK(mp_out.error() == cause);
        CHECK(json_in.error().cause == cause);
        CHECK(mp_in.error().cause == cause);
      }
    }
  }
}

TEST_CASE("两种格式在深层混合容器中恢复同级元素和标签", "[serialization][value-depth]") {
  constexpr auto id = guid::literal("5b971f36-ec9c-496f-a26c-7d2e439d0dc7");
  caors::value root{7};
  caors::value_path path;
  for (std::size_t level = 1; level < 256; ++level) {
    switch (level % 4) {
    case 0:
      root = caors::value::record(id, std::array{caors::record_field{"a", root},
                                                caors::record_field{"b", caors::value{11}}})
                 .value();
      path.emplace_back(caors::property_step{"a"});
      break;
    case 1:
      root = caors::value::tagged(caors::global_tag{id}, root).value();
      path.emplace_back(caors::tagged_step{caors::global_tag{id}});
      break;
    case 2:
      root = caors::value::sequence(caors::sequence_mode::identified,
                                   std::array{caors::sequence_element{id, root}})
                 .value();
      path.emplace_back(caors::identity_step{id});
      break;
    default:
      root = caors::value::map(std::array{caors::map_entry{caors::value{1U}, root},
                                         caors::map_entry{caors::value{2U}, caors::value{12}}})
                 .value();
      path.emplace_back(caors::key_step{caors::value{1U}});
      break;
    }
  }
  std::ranges::reverse(path);
  const ser::value_format_limits limits{.max_depth = 256};
  const auto text = ser::json::encode(root, limits);
  const auto bytes = ser::messagepack::encode(root, limits);
  REQUIRE(text);
  REQUIRE(bytes);
  const auto json = ser::json::decode(*text, limits);
  const auto mp = ser::messagepack::decode(bytes->view(), limits);
  REQUIRE(json);
  REQUIRE(mp);
  CHECK(caors::read_path(*json, path).value() == caors::value{7});
  CHECK(caors::read_path(*mp, path).value() == caors::value{7});
  // 重写整个文档，同时核对路径外的字段、映射项和身份。
  CHECK(ser::json::encode(*mp, limits).value() == *text);
  CHECK(std::ranges::equal(ser::messagepack::encode(*json, limits).value().view(), bytes->view()));
}

TEST_CASE("256 层记录树可修改叶子并在最后一个所有者离开后释放", "[core][value-depth]") {
  const auto baseline = caors::memory::statistics({}).live_bytes;
  {
    const auto root = nested_record(256);
    const caors::value_path path(255, caors::property_step{"child"});
    const caors::value_patch patch{{path, caors::replace_value{caors::value{8}}}};
    const auto updated = caors::apply_patch_with_inverse(root, patch);
    REQUIRE(updated);
    CHECK(caors::read_path(root, path).value() == caors::value{7});
    CHECK(caors::read_path(updated->output, path).value() == caors::value{8});
    const auto restored = caors::apply_patch(updated->output, updated->inverse);
    REQUIRE(restored);
    CHECK(caors::read_path(*restored, path).value() == caors::value{7});
    CHECK(caors::memory::statistics({}).live_bytes > baseline);
  }
  CHECK(caors::memory::statistics({}).live_bytes == baseline);
}
} // namespace
