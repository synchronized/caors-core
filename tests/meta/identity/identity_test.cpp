// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/runtime/type_id.h"
#include "caors/meta/cap/sequence/contract.h"

#include <catch2/catch_all.hpp>

namespace {
struct host_type {};
} // namespace

TEST_CASE("原生类型与能力协议共用类型编号", "[meta]") {
  using namespace caors;
  using namespace caors::meta;
  const auto host = type_id_of<host_type>();
  const auto protocol = cap::contract_id<cap::sequence>();
  REQUIRE(host);
  REQUIRE(protocol);
  CHECK(protocol == type_id_of<cap::sequence>());
  CHECK(protocol == cap::contract_id<const cap::sequence&>());
  CHECK(protocol != host);
}
