// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_factory_meta_type_default_factory_rejects_non_default_constructible_types_test.cpp

#include "caors/meta/error.h"
#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - zero argument constructor rejects non-default-constructible types",
          "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder = test_registry_builder.type<missing_default_factory_type>(
      "caors.test.type.factory_missing_default");
  builder.constructor<>();

  CHECK(builder.commit() == caors::meta::registration_errc::invalid_type);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<missing_default_factory_type>());
}

// 原测试文件：meta_type_factory_meta_type_factory_registers_custom_construction_strategy_test.cpp

#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - duplicate resource factory rejects the whole draft", "[meta]") {
  caors::meta::registry_builder registry;
  auto draft = registry.type<custom_factory_type>("caors.test.type.duplicate_factory");
  draft.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  draft.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  CHECK(draft.commit() == caors::meta::registration_errc::duplicate_component);
  const auto owner = registry.build().value();
  CHECK_FALSE((*owner).find_type<custom_factory_type>());
}

TEST_CASE("meta type - factory registers custom construction strategy", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder = test_registry_builder.type<custom_factory_type>("caors.test.type.factory_custom");
  builder.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  REQUIRE(builder.commit() == caors::error{});

  auto duplicate =
      test_registry_builder.type<custom_factory_type>("caors.test.type.factory_custom");
  duplicate.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  CHECK(duplicate.commit() == caors::meta::registration_errc::duplicate_id);
  const auto owner = test_registry_builder.build().value();
  const auto type = owner.resolve<custom_factory_type>();
  REQUIRE(type.constructions().size() == 1);
  CHECK(type.constructions().front().source() == caors::meta::construction_source::factory);

  const auto signature = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(signature);
  auto constructed = signature.value().invoke(type).value();
  REQUIRE(constructed.valid());
  auto* constructed_value = constructed.try_cast<custom_factory_type>();
  REQUIRE(constructed_value != nullptr);
  CHECK(constructed_value->value == 23);

  caors::any moved = std::move(constructed);
  REQUIRE(moved.valid());
  CHECK_FALSE(constructed.valid());
  auto* moved_value = moved.try_cast<custom_factory_type>();
  REQUIRE(moved_value != nullptr);
  CHECK(moved_value->value == 23);

  auto owned = signature.value().invoke(type).value();
  REQUIRE(owned.valid());
  auto* owned_value = owned.try_cast<custom_factory_type>();
  REQUIRE(owned_value != nullptr);
  CHECK(owned_value->value == 23);

  const int before = custom_factory_type::destroy_calls;
  moved.reset();
  owned.reset();
  CHECK(custom_factory_type::destroy_calls == before + 2);
}

TEST_CASE("meta type - factory registers resource-aware custom construction", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder =
      test_registry_builder.type<custom_factory_type>("caors.test.type.factory_resource");
  builder.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  REQUIRE(builder.commit() == caors::error{});

  const auto owner = test_registry_builder.build().value();
  const auto type = owner.resolve<custom_factory_type>();
  REQUIRE(type.valid());

  REQUIRE(type.constructions().size() == 1);
  CHECK(type.constructions().front().source() == caors::meta::construction_source::factory);

  caors::tracking_resource tracking(&caors::default_resource());
  const auto signature = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(signature);
  auto constructed = signature.value().invoke(type, {}, &tracking).value();
  REQUIRE(constructed.valid());
  auto* constructed_value = constructed.try_cast<custom_factory_type>();
  REQUIRE(constructed_value != nullptr);
  CHECK(constructed_value->value == 23);
  CHECK(tracking.statistics().allocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use >= sizeof(custom_factory_type));

  constructed.reset();
  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);

  auto owned = signature.value().invoke(type, {}, &tracking).value();
  REQUIRE(owned.valid());
  auto* owned_value = owned.try_cast<custom_factory_type>();
  REQUIRE(owned_value != nullptr);
  CHECK(owned_value->value == 23);
  CHECK(tracking.statistics().allocation_count == 2);
  CHECK(tracking.statistics().bytes_in_use >= sizeof(custom_factory_type));

  owned.reset();
  CHECK(tracking.statistics().deallocation_count == 2);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：meta_type_factory_meta_type_resource_default_construction_propagates_allocator_test.cpp

#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - resource default construction propagates allocator", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  using value_type = caors::vector<int>;

  const caors::meta::type static_type = caors::meta::resolve<value_type>();
  REQUIRE(static_type);
  REQUIRE_FALSE(static_type.name().empty());
  REQUIRE(test_registry_builder.type<value_type>(static_type.name().view()).commit() ==
          caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<value_type>();
  REQUIRE(type.valid());

  caors::tracking_resource tracking(&caors::default_resource());
  caors::any value = caors::meta::make_any(std::allocator_arg, &tracking, type);

  REQUIRE(value.valid());
  auto* values = value.try_cast<value_type>();
  REQUIRE(values != nullptr);
  CHECK(values->get_allocator().resource() == &tracking);

  const auto before_reserve = tracking.statistics().allocation_count;
  values->reserve(4);
  values->push_back(7);

  CHECK(values->front() == 7);
  CHECK(tracking.statistics().allocation_count > before_reserve);

  value.reset();

  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == tracking.statistics().deallocation_count);
}

TEST_CASE("选中的工厂失败后保留失败结果", "[meta][factory]") {
  struct sample {
    int value = 7;
  };
  caors::meta::registry_builder registry_builder;
  auto builder = registry_builder.type<sample>("local.null_factory");
  builder.factory(
      +[](caors::memory_resource*) -> void* { return nullptr; },
      +[](caors::memory_resource*, void*) noexcept {});
  REQUIRE(builder.commit().ok());
  const auto owner = registry_builder.build().value();
  auto type = owner.resolve<sample>();
  REQUIRE(caors::meta::make_any(type));
  const auto signature = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(signature);
  CHECK_FALSE(signature.value().invoke(type));
}
