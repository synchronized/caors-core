// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "serialization_test_support.h"

namespace {
using namespace caors;
using namespace caors::tests::serialization;
namespace ser = caors::serialization;
using actor = codec_string_view_pair_actor;

TEST_CASE("冻结 Plan 仅在提供稳定存储时恢复借用字符串", "[serialization]") {
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<std::string_view>(guid::literal("32eb257a-83b3-4638-b352-74be780beea6"))
                    .metadata(ser::use_capability<meta::cap::scalar>{})
                    .commit());
  REQUIRE_FALSE(types.type<actor>(guid::literal("87714892-0dbe-4611-9f1f-41c76b16b3e3"))
                    .property<&actor::first>("first")
                    .property<&actor::second>("second")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE_FALSE(
      plans.add_root<actor>(ser::plan_operation::capture | ser::plan_operation::restore_into));
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto compiled = frozen->find(registry.resolve<actor>()).value();
  actor target{"original", "other"};
  REQUIRE(ser::to_json(compiled, target).value() == R"({"first":"original","second":"other"})");
  ser::string_storage storage;
  {
    std::string input = R"({"first":"Ada","second":"Mina"})";
    auto rejected = ser::read_json_from(compiled, target, input);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
    CHECK(target.first == "original");
    CHECK(target.second == "other");
    REQUIRE(ser::read_json_from(compiled, target, input, {.string_view_storage = &storage}));
  }
  CHECK(target.first == "Ada");
  CHECK(target.second == "Mina");
  CHECK(storage.size() == 2);
  auto invalid = ser::read_json_from(compiled, target, R"({"first":"changed","second":1})",
                                     {.string_view_storage = &storage});
  REQUIRE_FALSE(invalid);
  CHECK(storage.size() == 2);
  CHECK(target.first == "Ada");
}
} // namespace
