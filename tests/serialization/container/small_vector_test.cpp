// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/small_vector.h"
#include "caors/containers/string.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "serialization_test_support.h"

namespace {

struct small_vector_actor {
  small_vector_actor() = default;
  explicit small_vector_actor(std::pmr::memory_resource& resource) : values(resource) {}

  caors::small_vector<caors::string, 1> values{};
};

} // namespace

TEST_CASE("冻结 Plan 用 JSON 和 MessagePack 恢复 small_vector 并保留目标资源",
          "[serialization][messagepack][small_vector]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<small_vector_actor>(
                  caors::stable_type_id::literal("26b8b864-a536-41a6-908a-f8fd93aa1f30"))
              .property<&small_vector_actor::values>("values")(ser::field{.required = true})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root<small_vector_actor>(ser::plan_operation::capture |
                                            ser::plan_operation::restore_into)
              .ok());
  auto frozen = plans.build().value();
  auto plan = frozen.find(registry.resolve<small_vector_actor>()).value();
  std::pmr::monotonic_buffer_resource source_resource, target_resource;
  small_vector_actor source{source_resource}, decoded{target_resource};
  source.values.emplace_back("Ada");
  source.values.emplace_back("Grace");
  REQUIRE_FALSE(source.values.uses_inline_storage());

  SECTION("JSON") {
    auto encoded = ser::json::encode(plan, source);
    REQUIRE(encoded);
    CHECK(*encoded == R"({"values":["Ada","Grace"]})");
    REQUIRE(ser::json::restore_into(plan, decoded, *encoded));
  }
  SECTION("MessagePack") {
    auto encoded = ser::messagepack::encode(plan, source);
    REQUIRE(encoded);
    REQUIRE(ser::messagepack::restore_into(plan, decoded, encoded->view()));
  }
  CHECK(decoded.values.resource() == &target_resource);
  REQUIRE(decoded.values.size() == 2);
  CHECK(decoded.values[0] == "Ada");
  CHECK(decoded.values[1] == "Grace");
  CHECK(decoded.values[0].get_allocator().resource() == &target_resource);
  CHECK(decoded.values[1].get_allocator().resource() == &target_resource);
}
