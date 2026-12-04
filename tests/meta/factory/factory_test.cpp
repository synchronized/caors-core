// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_factory_meta_type_default_factory_rejects_non_default_constructible_types_test.cpp

#include "caors/meta/error.h"
#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - default factory rejects non-default-constructible types", "[meta]") {
  caors::meta::registry test_registry;
  auto builder = caors::registration::type_<missing_default_factory_type>(
      test_registry, "caors.test.type.factory_missing_default");
  builder.factory();

  CHECK(builder.commit() == caors::meta::registration_errc::invalid_type);
  CHECK_FALSE(caors::meta::find<missing_default_factory_type>(test_registry));
}

// 原测试文件：meta_type_factory_meta_type_factory_registers_custom_construction_strategy_test.cpp

#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - factory registers custom construction strategy", "[meta]") {
  caors::meta::registry test_registry;
  auto builder = caors::registration::type_<custom_factory_type>(test_registry,
                                                                 "caors.test.type.factory_custom");
  builder.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  REQUIRE(builder.commit() == caors::error{});

  REQUIRE(builder.get().constructions().size() == 1);
  CHECK(builder.get().constructions().front().source() ==
        caors::meta::construction_source::factory);

  caors::any constructed = builder.get().create(caors::meta::construction_source::factory);
  REQUIRE(constructed.valid());
  auto* constructed_value = constructed.ref().try_get_mutable<custom_factory_type>();
  REQUIRE(constructed_value != nullptr);
  CHECK(constructed_value->value == 23);

  caors::any moved = std::move(constructed);
  REQUIRE(moved.valid());
  CHECK_FALSE(constructed.valid());
  auto* moved_value = moved.try_get_mutable<custom_factory_type>();
  REQUIRE(moved_value != nullptr);
  CHECK(moved_value->value == 23);

  caors::any owned = builder.get().create(caors::meta::construction_source::factory);
  REQUIRE(owned.valid());
  auto* owned_value = owned.try_get_mutable<custom_factory_type>();
  REQUIRE(owned_value != nullptr);
  CHECK(owned_value->value == 23);

  const int before = custom_factory_type::destroy_calls;
  moved.reset();
  owned.reset();
  CHECK(custom_factory_type::destroy_calls == before + 2);

  auto duplicate = caors::registration::type_<custom_factory_type>(
      test_registry, "caors.test.type.factory_custom");
  duplicate.factory(&construct_custom_factory_type, &destroy_custom_factory_type);
  CHECK(duplicate.commit() == caors::meta::registration_errc::duplicate_id);
}

TEST_CASE("meta type - factory registers resource-aware default construction", "[meta]") {
  caors::meta::registry test_registry;
  auto builder = caors::registration::type_<default_factory_type>(
      test_registry, "caors.test.type.factory_default");
  builder.factory();
  REQUIRE(builder.commit() == caors::error{});

  const caors::meta::type type = builder.get();
  REQUIRE(type.valid());

  REQUIRE(type.constructions().size() == 1);
  CHECK(type.constructions().front().source() == caors::meta::construction_source::factory);

  caors::tracking_resource tracking(&caors::get_system_memory_resource());
  caors::any constructed = type.create(caors::meta::construction_source::factory, {}, &tracking);
  REQUIRE(constructed.valid());
  auto* constructed_value = constructed.ref().try_get_mutable<default_factory_type>();
  REQUIRE(constructed_value != nullptr);
  CHECK(constructed_value->value == 11);
  CHECK(tracking.statistics().allocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use >= sizeof(default_factory_type));

  constructed.reset();
  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);

  caors::any owned = type.create(caors::meta::construction_source::factory, {}, &tracking);
  REQUIRE(owned.valid());
  auto* owned_value = owned.try_get_mutable<default_factory_type>();
  REQUIRE(owned_value != nullptr);
  CHECK(owned_value->value == 11);
  CHECK(tracking.statistics().allocation_count == 2);
  CHECK(tracking.statistics().bytes_in_use >= sizeof(default_factory_type));

  owned.reset();
  CHECK(tracking.statistics().deallocation_count == 2);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：meta_type_factory_meta_type_resource_default_construction_propagates_allocator_test.cpp

#include "meta_type_factory_test_support.h"

using namespace caors::tests::meta_type_factory;
TEST_CASE("meta type - resource default construction propagates allocator", "[meta]") {
  caors::meta::registry test_registry;
  using value_type = caors::vector<int>;

  const caors::meta::type static_type = caors::meta::resolve<value_type>();
  REQUIRE(static_type);
  REQUIRE_FALSE(static_type.name().empty());
  REQUIRE(
      caors::registration::type_<value_type>(test_registry, static_type.name().view()).commit() ==
      caors::error{});
  const caors::meta::type type = caors::meta::find<value_type>(test_registry);
  REQUIRE(type.valid());

  caors::tracking_resource tracking(&caors::get_system_memory_resource());
  caors::any value = caors::any::default_construct(type, &tracking);

  REQUIRE(value.valid());
  auto* values = value.try_get_mutable<value_type>();
  REQUIRE(values != nullptr);
  CHECK(values->get_allocator().resource() == &tracking);

  values->reserve(4);
  values->push_back(7);

  CHECK(values->front() == 7);
  CHECK(tracking.statistics().allocation_count >= 2);

  value.reset();

  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == tracking.statistics().deallocation_count);
}

TEST_CASE("选中的工厂失败后保留失败结果", "[meta][factory]") {
  struct sample {
    int value = 7;
  };
  caors::meta::registry registry;
  auto builder = caors::registration::type_<sample>(registry, "local.null_factory");
  builder.factory(
      +[](caors::memory_resource*) -> void* { return nullptr; },
      +[](caors::memory_resource*, void*) noexcept {});
  REQUIRE_FALSE(builder.commit());
  auto type = builder.get();
  REQUIRE(type.create_value());
  CHECK(type.create());
  CHECK_FALSE(type.create(caors::meta::construction_source::factory));
}
