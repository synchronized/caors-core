// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_registration_type_builder_can_attach_to_explicit_meta_type_test.cpp

#include "actor_plan_test_support.h"
#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/plan_set.h"
#include "serialization_test_support.h"

namespace {

struct category {
  std::string_view text;
};

struct schema_metadata_actor {
  int value = 0;
};

} // namespace

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration builder commits meta and schema together",
          "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder
          .type<explicit_meta_serialization_actor>("caors.test.serialization.explicit_meta_actor")
          .property("id", &explicit_meta_serialization_actor::id, caors::serialization::field{})
          .metadata(caors::serialization::record{})
          .commit();
  REQUIRE(registration_result_ok(status));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<explicit_meta_serialization_actor>();
  REQUIRE(type.valid());
  CHECK(test_registry.find_type<explicit_meta_serialization_actor>().id() == type.id());
  CHECK(type.metadata().find<caors::serialization::record>());

  const auto id = type.find_property("id");
  REQUIRE(id);
  CHECK(id.metadata().find<caors::serialization::field>());
}

// 原测试文件：serialization_registration_error_registration_can_happen_before_reflection_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration commits schema and fields atomically", "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(registration_result_ok(
      test_registry_builder
          .type<serialization_first_actor>("caors.test.serialization.serialization_first_actor")
          .property("id", &serialization_first_actor::id,
                    caors::serialization::field{.name = "actor_id"})
          .metadata(caors::serialization::record{})
          .commit()));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  auto property = test_registry.find_type<serialization_first_actor>().find_property("id");
  REQUIRE(property);
  auto field = property.metadata().find<caors::serialization::field>();
  REQUIRE(field);
  CHECK(field->name == "actor_id");
}

// 原测试文件：serialization_registration_error_reports_missing_configured_reflection_field_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects duplicate annotated properties", "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<missing_field_actor>("caors.test.serialization.missing_field")
          .property("id", &missing_field_actor::id)
          .property("id", &missing_field_actor::id, caors::serialization::field{})
          .commit();

  CHECK(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::duplicate_field);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<missing_field_actor>());
}

// 原测试文件：serialization_registration_error_reports_missing_serialization_metadata_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - reports missing serialization metadata", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<reflected_only_actor>(
                  caors::stable_type_id::literal("da41cb33-94cd-4b7f-8776-23140cb98e5b"))
              .property<&reflected_only_actor::id>("id")
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<reflected_only_actor>().ok());
  auto result = builder.build();
  REQUIRE_FALSE(result);
  CHECK(result.error().cause == ser::errc::unsupported);
}

TEST_CASE("冻结计划拒绝缺少持久化策略的字段", "[serialization]") {
  namespace ser = caors::serialization;
  auto check = []<class T>(caors::guid id) {
    caors::meta::registry_builder types;
    REQUIRE(types.type<T>(caors::stable_type_id{id})
                .template property<&T::value>("value")
                .metadata(ser::record{ser::record_policy::all})
                .commit()
                .ok());
    auto registry = types.build().value();
    for (auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
      ser::plan_set_builder builder{registry};
      REQUIRE(builder.add_root<T>(operation).ok());
      auto rejected = builder.build();
      REQUIRE_FALSE(rejected);
      CHECK(rejected.error().cause == ser::errc::unsupported);
      CHECK(rejected.error().path == caors::vector<caors::string>{"value"});
    }
  };
  check.template operator()<unsupported_field_actor>(
      caors::guid::literal("39de37c5-83f1-46b6-a142-5c8c96bf4987"));
  check.template operator()<weak_ptr_actor>(
      caors::guid::literal("1059b7d0-3b85-4d02-9984-60a3bfe8d507"));
}

// 原测试文件：serialization_registration_explicit_registration_reports_missing_meta_type_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration requires a valid named type", "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<explicit_meta_serialization_actor>("")
          .metadata(caors::serialization::record{caors::serialization::record_policy::all})
          .commit();

  CHECK(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::invalid_argument);
}

// 原测试文件：serialization_registration_metadata_renames_and_skips_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - field metadata renames and skips fields", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<configured_actor>(
                  caors::stable_type_id::literal("9edca841-77ec-45f9-8b74-c19bdb205206"))
              .property<&configured_actor::id>("id")
              .property<&configured_actor::health>("health")(ser::field{.name = "hp"})
              .property<&configured_actor::debug>("debug")(
                  ser::field{.policy = ser::field_policy::exclude})
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [plans, type] = record_plans<configured_actor>(types);
  const auto result = caors::serialization::json::encode(plans.find(type).value(),
                                                         configured_actor{7, 42.5F, true});
  REQUIRE(result);
  CHECK(*result == R"({"hp":42.5,"id":7})");
}

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registers type schema metadata", "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  require_serializable_actor_metadata(test_registry_builder);
  const caors::error duplicate =
      test_registry_builder.type<serializable_actor>("caors.test.serialization.actor")
          .metadata(caors::serialization::record{caors::serialization::record_policy::all})
          .commit();
  CHECK(duplicate.failed());
  CHECK(duplicate.code().category() == caors::meta::error_category());
  CHECK(duplicate == caors::meta::registration_errc::duplicate_id);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<serializable_actor>();
  const auto* record = type.metadata().find<caors::serialization::record>();
  REQUIRE(record);
  CHECK(record->policy == caors::serialization::record_policy::all);
  CHECK_FALSE(type.find_property("id").metadata().find<caors::serialization::field>());
}

TEST_CASE("序列化记录和游戏分类注解可以独立查询", "[serialization]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder
          .type<schema_metadata_actor>("caors.test.serialization.schema_metadata_actor")
          .metadata(category{"serialization"})
          .property("value", &schema_metadata_actor::value,
                    caors::serialization::field{.name = "v"})
          .metadata(caors::serialization::record{})
          .commit();

  REQUIRE(registration_result_ok(status));

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<schema_metadata_actor>();
  REQUIRE(type);
  const auto* record = type.metadata().find<caors::serialization::record>();
  REQUIRE(record);
  CHECK(record->policy == caors::serialization::record_policy::explicit_only);
  const auto property = type.find_property("value");
  REQUIRE(property);
  const auto* field = property.metadata().find<caors::serialization::field>();
  REQUIRE(field);
  CHECK(field->name == "v");

  const auto* annotation = type.metadata().find<category>();
  REQUIRE(annotation);
  CHECK(annotation->text == "serialization");
}
