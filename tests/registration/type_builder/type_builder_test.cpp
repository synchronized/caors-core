// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/meta/error.h"
#include "caors/serialization/metadata.h"
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif
#include "caors/meta/registration.h"
#include "caors/serialization/error.h"

#include "caors/meta/method.h"
#include "caors/meta/property.h"

#include <catch2/catch_all.hpp>

#include <typeinfo>

namespace {

template <typename Key>
concept registry_lookup_key =
    requires(const caors::meta::registry& registry, const Key& key) { registry.find_type(key); };

static_assert(registry_lookup_key<caors::type_id>);
static_assert(!registry_lookup_key<std::type_info>);

struct registration_actor final {
  int value = 0;

  void set_value(int next) { value = next; }
};

struct registration_validate_type {
  int value = 0;
};

struct duplicate_field_annotation_actor {
  int value = 0;
};

struct registration_frozen_validate_type {
  int value = 0;
};

} // namespace

TEST_CASE("registration - type builder registers reflected fields and serialization together",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::meta::type fallback = caors::meta::resolve<registration_actor>();
  REQUIRE(fallback);
  REQUIRE_FALSE(caors::meta::detail::type_access::registered_record_of(fallback));
  const auto* fallback_value_ops = fallback.storage_ops();
  REQUIRE(fallback_value_ops != nullptr);

  const caors::error status =
      test_registry_builder.type<registration_actor>("caors.test.registration.actor")
          .property("value", &registration_actor::value, caors::serialization::field{})
          .method("set_value", &registration_actor::set_value)
          .metadata(caors::serialization::record{})
          .commit();

  REQUIRE(status == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type meta_type = test_registry.find_type<registration_actor>();
  REQUIRE(meta_type.valid());
  CHECK(meta_type.name() == caors::string_name{"caors.test.registration.actor"});
  CHECK(meta_type.id() == fallback.id());
  const auto* registered_value_ops = meta_type.storage_ops();
  REQUIRE(registered_value_ops != nullptr);
  CHECK(registered_value_ops->size == fallback_value_ops->size);
  CHECK(registered_value_ops->alignment == fallback_value_ops->alignment);
  CHECK(meta_type.native_ops()->value_construct == fallback.native_ops()->value_construct);
  CHECK(registered_value_ops->destroy == fallback_value_ops->destroy);
  CHECK(static_cast<bool>(meta_type.find_property("value")));
  CHECK(static_cast<bool>(meta_type.find_method("set_value")));

  const auto* record = meta_type.metadata().find<caors::serialization::record>();
  REQUIRE(record);
  CHECK(record->policy == caors::serialization::record_policy::explicit_only);
  const auto property = meta_type.find_property("value");
  REQUIRE(property);
  CHECK(property.metadata().find<caors::serialization::field>());
}

TEST_CASE("registration - duplicate type builder commit does not mutate registered data",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  struct duplicate_actor {
    int first = 0;
    int second = 0;
  };

  REQUIRE(test_registry_builder.type<duplicate_actor>("caors.test.registration.duplicate")
              .property("first", &duplicate_actor::first, caors::serialization::field{})
              .metadata(caors::serialization::record{})
              .commit() == caors::error{});

  const caors::error duplicate_status =
      test_registry_builder.type<duplicate_actor>("caors.test.registration.duplicate")
          .property("second", &duplicate_actor::second, caors::serialization::field{})
          .metadata(caors::serialization::record{})
          .commit();
  REQUIRE(duplicate_status.failed());
  CHECK(duplicate_status == caors::meta::registration_errc::duplicate_id);

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type old_meta_type = test_registry.find_type<duplicate_actor>();
  REQUIRE(old_meta_type.valid());
  REQUIRE(static_cast<bool>(old_meta_type.find_property("first")));
  REQUIRE_FALSE(static_cast<bool>(old_meta_type.find_property("second")));

  const caors::meta::type meta_type = test_registry.find_type<duplicate_actor>();
  REQUIRE(meta_type.valid());
  CHECK(static_cast<bool>(meta_type.find_property("first")));
  CHECK_FALSE(static_cast<bool>(meta_type.find_property("second")));
  CHECK(static_cast<bool>(old_meta_type.find_property("first")));
  CHECK_FALSE(static_cast<bool>(old_meta_type.find_property("second")));

  const auto* record = meta_type.metadata().find<caors::serialization::record>();
  REQUIRE(record);
  CHECK(record->policy == caors::serialization::record_policy::explicit_only);
  const auto property = meta_type.find_property("first");
  REQUIRE(property);
  CHECK(property.metadata().find<caors::serialization::field>());
}

TEST_CASE("registration - type builder validate does not publish type", "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder = test_registry_builder.type<registration_validate_type>(
      "caors.test.registration.validate_type");
  builder.property("value", &registration_validate_type::value, caors::serialization::field{})
      .metadata(caors::serialization::record{});

  REQUIRE(builder.validate().ok());
  REQUIRE(test_registry_builder.type<registration_validate_type>().validate().ok());
  REQUIRE(builder.commit().ok());
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK(test_registry.find_type<registration_validate_type>().valid());
}

TEST_CASE("registration - type builder rejects repeated field annotations before publish",
          "[registration]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder = test_registry_builder.type<duplicate_field_annotation_actor>(
      "caors.test.registration.duplicate_field_annotation");
  builder
      .property("value", &duplicate_field_annotation_actor::value, caors::serialization::field{},
                caors::serialization::field{})
      .metadata(caors::serialization::record{});

  CHECK(builder.validate() == caors::meta::registration_errc::duplicate_component);
  CHECK(builder.commit() == caors::meta::registration_errc::duplicate_component);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<duplicate_field_annotation_actor>());
}

TEST_CASE("registration - type builder validate reports frozen registry", "[registration]") {
  caors::meta::registry_builder registry_builder;
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  REQUIRE(registry.frozen());

  auto builder = registry_builder.type<registration_frozen_validate_type>(
      "caors.test.registration.frozen_validate");
  builder.property("value", &registration_frozen_validate_type::value);

  const caors::error status = builder.validate();
  REQUIRE(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::invalid_argument);
  CHECK_FALSE(registry.find_type<registration_frozen_validate_type>());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("Schema 注册分配失败时撤销所有索引，再次注册可成功", "[registration]") {
  using namespace caors;
  constexpr auto id = guid::literal("370adbad-d465-4b21-b676-3be2568837e0");
  constexpr auto name = "test.schema.atomic";
  for (std::size_t attempt = 1;; ++attempt) {
    tests::failing_resource resource;
    meta::registry_builder registry_builder{meta::registry_options{.internal_resource = &resource}};
    auto make = [&] {
      auto builder =
          registry_builder.type<registration_validate_type>(caors::stable_type_id{id}, name);
      builder.property("value", &registration_validate_type::value, caors::serialization::field{})
          .metadata(caors::serialization::record{});
      return builder;
    };
    auto builder = make();
    resource.fail_at = resource.allocations + attempt;
    try {
      const auto status = builder.commit();
      REQUIRE(status.ok());
      break;
    } catch (const std::bad_alloc&) {
      REQUIRE(builder.validate().ok());
      REQUIRE(builder.commit().ok());
      const auto owner = registry_builder.build().value();
      const auto& registry = *owner;
      CHECK(registry.find_type(caors::stable_type_id{id})
                .same_context_type(registry.find_type(name)));
      CHECK(registry.find_type(type_id_of<registration_validate_type>())
                .same_context_type(registry.find_type(name)));
      REQUIRE(registry.find_type(name).metadata().find<serialization::record>());
    }
  }
}
#endif
