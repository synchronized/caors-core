// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/type_id_debug.h"
#include "caors/meta/cap/sequence/contract.h"

#include <catch2/catch_all.hpp>

#include <algorithm>

namespace {
struct identity_debug_type {};
} // namespace

TEST_CASE("原生类型与能力协议共用类型编号和调试快照", "[meta]") {
  using namespace caors;
  using namespace caors::meta;
  const auto host = type_id_of<identity_debug_type>();
  const auto protocol = cap::contract_id<cap::sequence>();
  REQUIRE(host);
  REQUIRE(protocol);
  CHECK(protocol == type_id_of<cap::sequence>());
  CHECK(protocol == cap::contract_id<const cap::sequence&>());
  CHECK(protocol != host);
  const auto records = base::identity_debug_snapshot();
  for (const auto id : {host, protocol}) {
    const auto name = base::find_identity_debug_name(id);
    REQUIRE_FALSE(name.empty());
    CHECK(base::find_identity_debug_id(name) == id);
    CHECK(std::ranges::count(records, id, &base::identity_debug_record::id) == 1);
    const auto entry = std::ranges::find(records, id, &base::identity_debug_record::id);
    REQUIRE(entry != records.end());
    CHECK(entry->canonical_name == name);
  }
}

TEST_CASE("未知名称和无效编号的调试查询返回空值", "[meta]") {
  CHECK(caors::base::find_identity_debug_name({}).empty());
  CHECK_FALSE(caors::base::find_identity_debug_id("caors.test.missing.capability"));
}
