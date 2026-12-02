// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_registration_type_builder_can_attach_to_explicit_meta_type_test.cpp

#include "caors/meta/error.h"
#include "caors/serialization/error.h"
#include "serialization_test_support.h"

namespace {

struct schema_capability_metadata_actor {
  int value = 0;
};

} // namespace

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration builder commits meta and schema together",
          "[serialization]") {
  const caors::error status = caors::registration::type_<explicit_meta_serialization_actor>(
                                  "caors.test.serialization.explicit_meta_actor")
                                  .meta()
                                  .property("id", &explicit_meta_serialization_actor::id)
                                  .serialization()
                                  .field("id")
                                  .commit();
  REQUIRE(registration_result_ok(status));

  const caors::meta::type type = caors::meta::find<explicit_meta_serialization_actor>();
  REQUIRE(type.valid());
  CHECK(caors::meta::find<explicit_meta_serialization_actor>().id() == type.id());
  CHECK(caors::serialization::contains(type));

  const explicit_meta_serialization_actor actor{42};
  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);

  REQUIRE(text.succeeded());
  CHECK(*text == R"({"id":42})");
}

// 原测试文件：serialization_registration_error_registration_can_happen_before_reflection_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration commits schema and fields atomically", "[serialization]") {
  REQUIRE(registration_result_ok(caors::registration::type_<serialization_first_actor>(
                                     "caors.test.serialization.serialization_first_actor")
                                     .meta()
                                     .property("id", &serialization_first_actor::id)
                                     .serialization()
                                     .field("id", "actor_id")
                                     .commit()));

  const serialization_first_actor actor{9};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.succeeded());
  CHECK(*result == R"({"actor_id":9})");
}

// 原测试文件：serialization_registration_error_rejects_weak_pointer_deserialization_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects weak pointer deserialization", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<weak_ptr_actor>("caors.test.serialization.weak_ptr_actor")
          .meta()
          .property("value", &weak_ptr_actor::value)
          .serialization()
          .commit()));

  weak_ptr_actor actor{};
  const caors::error result = caors::read_json_from(actor, R"({"value":7})");

  REQUIRE(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::unsupported);
  CHECK(actor.value.expired());
}

// 原测试文件：serialization_registration_error_reports_missing_configured_reflection_field_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - reports missing configured reflection field", "[serialization]") {
  const caors::error status =
      caors::registration::type_<missing_field_actor>("caors.test.serialization.missing_field")
          .meta()
          .property("id", &missing_field_actor::id)
          .serialization()
          .field("missing")
          .commit();

  CHECK(status.failed());
  CHECK(status.code().category() == caors::serialization::error_category());
  CHECK(status == caors::serialization::errc::not_found);
}

// 原测试文件：serialization_registration_error_reports_missing_serialization_metadata_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - reports missing serialization metadata", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<reflected_only_actor>("caors.test.serialization.reflected_only")
          .meta()
          .property("id", &reflected_only_actor::id)
          .commit()));

  const reflected_only_actor actor{3};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.failed());
  CHECK(result.error().code().category() == caors::serialization::error_category());
  CHECK(result.error() == caors::serialization::errc::missing_type);
  CHECK_THROWS_AS(result.value(), std::bad_variant_access);
}

// 原测试文件：serialization_registration_error_reports_unsupported_reflected_field_kind_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - reports unsupported reflected field kind", "[serialization]") {
  REQUIRE(registration_result_ok(caors::registration::type_<unsupported_field_actor>(
                                     "caors.test.serialization.unsupported_field")
                                     .meta()
                                     .property("value", &unsupported_field_actor::value)
                                     .serialization()
                                     .commit()));

  const unsupported_field_actor actor{{1}};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.failed());
  CHECK(result.error().code().category() == caors::serialization::error_category());
  CHECK(result.error() == caors::serialization::errc::unsupported);
}

// 原测试文件：serialization_registration_error_reports_unsupported_weak_pointer_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - reports unsupported weak pointer fields", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<weak_ptr_actor>("caors.test.serialization.weak_ptr_actor")
          .meta()
          .property("value", &weak_ptr_actor::value)
          .serialization()
          .commit()));

  const std::shared_ptr<int> value = std::make_shared<int>(7);
  const weak_ptr_actor actor{value};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.failed());
  CHECK(result.error().code().category() == caors::serialization::error_category());
  CHECK(result.error() == caors::serialization::errc::unsupported);
}

// 原测试文件：serialization_registration_explicit_registration_reports_missing_meta_type_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registration requires a valid named type", "[serialization]") {
  const caors::error status =
      caors::registration::type_<explicit_meta_serialization_actor>("").serialization().commit();

  CHECK(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::invalid_argument);
}

// 原测试文件：serialization_registration_metadata_renames_and_skips_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - field metadata renames and skips fields", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<configured_actor>("caors.test.serialization.configured_actor")
          .meta()
          .property("id", &configured_actor::id)
          .property("health", &configured_actor::health)
          .property("debug", &configured_actor::debug)
          .serialization()
          .field("health", "hp")
          .field("debug", {}, true)
          .field("id")
          .commit()));

  const configured_actor actor{7, 42.5F, true};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.succeeded());
  CHECK(*result == R"({"hp":42.5,"id":7})");
}

// 原测试文件：serialization_registration_registers_type_schema_capability_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - registers type schema capability", "[serialization]") {
  const caors::error status =
      caors::registration::type_<serializable_actor>("caors.test.serialization.actor")
          .meta()
          .property("id", &serializable_actor::id)
          .property("health", &serializable_actor::health)
          .property("active", &serializable_actor::active)
          .property("name", &serializable_actor::name)
          .serialization()
          .commit();

  CHECK(registration_result_ok(status));
  const caors::meta::type type = caors::meta::find<serializable_actor>();
  CHECK(caors::serialization::contains(type));
  CHECK(caors::serialization::find_schema(type));
  CHECK(type.has_capability<caors::serialization::schema_capability>());
  CHECK(type.get_capability<caors::serialization::schema_capability>());
  CHECK(caors::serialization::size() >= 1);

  const caors::error duplicate =
      caors::registration::type_<serializable_actor>("caors.test.serialization.actor")
          .serialization()
          .commit();
  CHECK(duplicate.failed());
  CHECK(duplicate.code().category() == caors::meta::error_category());
  CHECK(duplicate == caors::meta::registration_errc::duplicate_id);
}

TEST_CASE("serialization - schema capability data coexists with type metadata", "[serialization]") {
  const caors::error status = caors::registration::type_<schema_capability_metadata_actor>(
                                  "caors.test.serialization.schema_capability_metadata_actor")
                                  .meta()
                                  .metadata("category", "serialization")
                                  .property("value", &schema_capability_metadata_actor::value)
                                  .serialization()
                                  .field("value", "v")
                                  .commit();

  REQUIRE(registration_result_ok(status));

  const caors::meta::type type = caors::meta::find<schema_capability_metadata_actor>();
  REQUIRE(type);
  const caors::serialization::schema_view schema =
      type.get_capability<caors::serialization::schema_capability>();
  REQUIRE(schema);
  CHECK(type.has_capability<caors::serialization::schema_capability>());
  CHECK(schema.field_count() == 1);
  REQUIRE(schema.field_at(0) != nullptr);
  CHECK(schema.field_at(0)->field_name == "value");
  CHECK(schema.field_at(0)->serialized_name == "v");

  const caors::serialization::type_schema* raw_schema =
      caors::meta::type_capability_traits<caors::serialization::schema_capability>::get_raw(type);
  REQUIRE(raw_schema != nullptr);
  CHECK(raw_schema == schema.raw());
  CHECK(type.metadata().find<caors::serialization::type_schema>() == raw_schema);
  CHECK_FALSE(caors::meta::detail::find_type_capability(
      type, caors::meta::capability_key_of<caors::serialization::schema_capability>()));

  const caors::meta::metadata_value* category = type.find_metadata(caors::string_name{"category"});
  REQUIRE(category != nullptr);
  CHECK(*category->as_string() == "serialization");
}
