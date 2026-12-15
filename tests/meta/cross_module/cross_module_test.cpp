// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "cross_module_test_support.h"

#include "caors/meta/detail/type/access.h"

#include <vector>

using namespace caors::tests::cross_module;

TEST_CASE("meta static type data is unique across translation units", "[meta]") {
  const caors::meta::type local = caors::meta::resolve<cross_module_static_type>();
  CHECK(caors::meta::detail::type_access::native_of(local) == native_descriptor_from_support_tu());

  const caors::meta::type sequence = caors::meta::resolve<std::vector<int>>();
  CHECK(caors::meta::cap::detail::selected_binding<caors::meta::cap::sequence>(sequence) ==
        sequence_binding_from_support_tu());

  const caors::meta::type text = caors::meta::resolve<std::string>();
  const auto* scalar = caors::meta::cap::detail::selected_binding<caors::meta::cap::scalar>(text);
  REQUIRE(scalar != nullptr);
  CHECK(scalar == scalar_binding_from_support_tu());
}

TEST_CASE("另一翻译单元登记的属性可冻结为序列化计划", "[meta][serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(register_schema_actor(types).ok());
  auto registry = types.build().value();
  auto type = registry.resolve<cross_module_schema_actor>();
  REQUIRE(type.properties().size() == 2);
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<cross_module_schema_actor>(ser::plan_operation::capture).ok());
  auto frozen = plans.build().value();
  auto plan = frozen.find(type).value();
  auto schema = plan.export_schema().value();
  const auto& record = std::get<ser::schema_record>(schema.nodes()[schema.root()]);
  REQUIRE(record.fields.size() == 2);
  CHECK(record.fields.front().name == "actor_id");
  CHECK(record.fields.back().name == "health");

  const cross_module_schema_actor instance{42, 12.5F};
  auto text = ser::json::encode(plan, instance);
  REQUIRE(text);
  CHECK(*text == R"({"actor_id":42,"health":12.5})");
}

// 原测试文件：cross_module_meta_property_handles_remain_valid_after_later_registrations_test.cpp

#include "cross_module_test_support.h"

using namespace caors::tests::cross_module;
TEST_CASE("meta - field handles remain valid after later registrations", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(meta_property_result_ok(
      test_registry_builder.type<cross_module_actor>("caors.test.meta.cross_module_actor")
          .property("id", &cross_module_actor::id)
          .property("health", &cross_module_actor::health)
          .commit()));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto reflected = test_registry.find_type("caors.test.meta.cross_module_actor");
  REQUIRE(reflected);

  auto id = reflected.find_property("id");
  REQUIRE(id);
  REQUIRE(id.valid());

  caors::meta::registry_builder next;
  REQUIRE(meta_property_result_ok(
      next.type<cross_module_late_registered>("caors.test.meta.cross_module_late_registered")
          .property("value", &cross_module_late_registered::value)
          .commit()));

  const auto other = next.build().value();
  REQUIRE(other.resolve(caors::type_id_of<cross_module_late_registered>()));
  CHECK_FALSE(other.owns(reflected));
  const cross_module_actor instance{7, 12.0F};
  const auto value = id.try_get<int>(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(value.has_value());
  CHECK(*value == 7);
  CHECK(id.valid());
}
