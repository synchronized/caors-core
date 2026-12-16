// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory.h"
#include "caors/meta.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>

#include <array>

namespace {

struct meta_default_create_type {
  int value = 11;
};

struct meta_factory_create_type {
  meta_factory_create_type() = default;
  explicit meta_factory_create_type(int input) : value(input) {}

  int value = 1;
};

struct meta_resource_factory_create_type {
  explicit meta_resource_factory_create_type(int input) : value(input) {}

  int value = 0;
};

struct meta_constructor_create_type {
  explicit meta_constructor_create_type(int input) : value(input) {}

  int value = 0;
};

struct meta_rvalue_constructor_create_type {
  explicit meta_rvalue_constructor_create_type(int&& input) : value(input) { input = -1; }

  int value = 0;
};

struct meta_factory_constructor_priority_type {
  meta_factory_constructor_priority_type() = default;

  int value = 3;
};

struct meta_missing_create_type {
  explicit meta_missing_create_type(int input) : value(input) {}

  int value = 0;
};

void* construct_meta_factory_create_type(caors::memory_resource* resource) {
  if (resource != nullptr) {
    return caors::make<meta_factory_create_type>(resource, 42);
  }

  return new meta_factory_create_type(42);
}

void destroy_meta_factory_create_type(caors::memory_resource* resource, void* value) noexcept {
  auto* typed = static_cast<meta_factory_create_type*>(value);
  if (resource != nullptr) {
    caors::destroy(typed, resource);
    return;
  }

  delete typed;
}

void* construct_meta_resource_factory_create_type(caors::memory_resource* resource) {
  if (resource != nullptr) {
    return caors::make<meta_resource_factory_create_type>(resource, 43);
  }

  return new meta_resource_factory_create_type(43);
}

void destroy_meta_resource_factory_create_type(caors::memory_resource* resource,
                                               void* value) noexcept {
  auto* typed = static_cast<meta_resource_factory_create_type*>(value);
  if (resource != nullptr) {
    caors::destroy(typed, resource);
    return;
  }

  delete typed;
}

void* construct_meta_factory_constructor_priority_type(caors::memory_resource* resource) {
  auto* value = caors::make<meta_factory_constructor_priority_type>(resource);
  if (value != nullptr) {
    value->value = 44;
  }
  return value;
}

void destroy_meta_factory_constructor_priority_type(caors::memory_resource* resource,
                                                    void* value) noexcept {
  caors::destroy(static_cast<meta_factory_constructor_priority_type*>(value), resource);
}

} // namespace

TEST_CASE("meta type creation - explicit factory and default construction are independent",
          "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<meta_factory_create_type>("caors.test.meta.factory_create")
          .factory(&construct_meta_factory_create_type, &destroy_meta_factory_create_type)
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_factory_create_type>();
  REQUIRE(type.valid());
  CHECK(type.value_constructible());

  const auto signature = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(signature);
  auto value = signature.value().invoke(type).value();
  REQUIRE(value.valid());
  auto* created = value.try_cast<meta_factory_create_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 42);

  caors::any default_value = caors::meta::make_any(type);
  REQUIRE(default_value.valid());
  auto* default_created = default_value.try_cast<meta_factory_create_type>();
  REQUIRE(default_created != nullptr);
  CHECK(default_created->value == 1);
}

TEST_CASE("meta type creation - value initializes a type without a registered constructor",
          "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<meta_default_create_type>("caors.test.meta.default_create")
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_default_create_type>();
  REQUIRE(type.valid());
  CHECK(type.value_constructible());

  CHECK_FALSE(type.constructions().match(caors::meta::construction_source::constructor));
  auto value = caors::meta::make_any(type);
  REQUIRE(value.valid());
  auto* created = value.try_cast<meta_default_create_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 11);
}

TEST_CASE("meta type creation - reports non constructible types", "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<meta_missing_create_type>("caors.test.meta.missing_create")
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_missing_create_type>();
  REQUIRE(type.valid());
  CHECK_FALSE(type.value_constructible());
  CHECK_FALSE(type.constructions().match(caors::meta::construction_source::constructor));
  CHECK_FALSE(caors::meta::make_any(type));
}

TEST_CASE("meta type creation - keeps factory resource ownership", "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder
          .type<meta_resource_factory_create_type>("caors.test.meta.resource_factory_create")
          .factory(&construct_meta_resource_factory_create_type,
                   &destroy_meta_resource_factory_create_type)
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_resource_factory_create_type>();
  REQUIRE(type.valid());
  CHECK_FALSE(type.constructions().match(caors::meta::construction_source::constructor));
  CHECK_FALSE(type.value_constructible());

  caors::tracking_resource tracking{&caors::default_resource()};

  const auto signature = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(signature);
  auto value = signature.value().invoke(type, {}, &tracking).value();
  REQUIRE(value.valid());
  auto* created = value.try_cast<meta_resource_factory_create_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 43);
  CHECK(tracking.statistics().allocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use >= sizeof(meta_resource_factory_create_type));

  value.reset();
  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("meta type creation - uses registered constructor arguments", "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder.type<meta_constructor_create_type>("caors.test.meta.constructor_create")
          .constructor<int>()
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_constructor_create_type>();
  REQUIRE(type.valid());
  CHECK_FALSE(type.value_constructible());
  CHECK_FALSE(type.constructions().match(caors::meta::construction_source::constructor));

  int input = 37;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  const auto signature =
      type.constructions().match(caors::meta::construction_source::constructor, arguments);
  REQUIRE(signature);
  CHECK(signature.kind() == caors::meta::match_kind::exact);
  auto value = signature.value().invoke(type, arguments).value();
  REQUIRE(value.valid());
  auto* created = value.try_cast<meta_constructor_create_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 37);

  float wrong = 3.0F;
  std::array<caors::argument, 1> wrong_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(wrong)>(*test_registry_owner), wrong))};
  const auto missing =
      type.constructions().match(caors::meta::construction_source::constructor, wrong_arguments);
  CHECK_FALSE(missing);
  CHECK_FALSE(missing.is_ambiguous());
  CHECK(missing.kind() == caors::meta::match_kind::none);
}

TEST_CASE("meta type creation - supports rvalue constructor arguments", "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status =
      test_registry_builder
          .type<meta_rvalue_constructor_create_type>("caors.test.meta.rvalue_constructor_create")
          .constructor<int&&>()
          .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_rvalue_constructor_create_type>();
  REQUIRE(type.valid());

  int input = 17;
  std::array<caors::argument, 1> lvalue_arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(input)>(*test_registry_owner), input))};
  CHECK_FALSE(
      type.constructions().match(caors::meta::construction_source::constructor, lvalue_arguments));
  CHECK(input == 17);

  auto movable = 21;
  std::array<caors::argument, 1> rvalue_arguments{
      caors::meta::argument::move(caors::meta::make_any_ref(
          caors::meta::resolve<decltype(movable)>(*test_registry_owner), movable))};
  const auto signature =
      type.constructions().match(caors::meta::construction_source::constructor, rvalue_arguments);
  REQUIRE(signature);
  auto value = signature.value().invoke(type, rvalue_arguments).value();
  REQUIRE(value.valid());
  const auto* created = value.try_cast<const meta_rvalue_constructor_create_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 21);
}

TEST_CASE("meta type creation - selects constructor and factory independently",
          "[meta][type_creation]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::error status = test_registry_builder
                                  .type<meta_factory_constructor_priority_type>(
                                      "caors.test.meta.factory_constructor_priority")
                                  .factory(&construct_meta_factory_constructor_priority_type,
                                           &destroy_meta_factory_constructor_priority_type)
                                  .constructor<>()
                                  .commit();
  CHECK(status.ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  caors::meta::type type = test_registry.find_type<meta_factory_constructor_priority_type>();
  REQUIRE(type.valid());

  const auto signature = type.constructions().match(caors::meta::construction_source::constructor);
  REQUIRE(signature);
  auto value = signature.value().invoke(type).value();
  REQUIRE(value.valid());
  auto* created = value.try_cast<meta_factory_constructor_priority_type>();
  REQUIRE(created != nullptr);
  CHECK(created->value == 3);
  const auto factory = type.constructions().match(caors::meta::construction_source::factory);
  REQUIRE(factory);
  const auto factory_copy = factory.value();
  auto factory_value = factory_copy.invoke(type).value();
  REQUIRE(factory_value.try_cast<const meta_factory_constructor_priority_type>());
  CHECK(factory_value.try_cast<const meta_factory_constructor_priority_type>()->value == 44);
}

TEST_CASE("同参数数量的构造签名按类型与引用权限选择", "[meta][type_creation]") {
  struct picked {
    explicit picked(int& source) : value(++source) {}
    explicit picked(float&& source) : value(static_cast<int>(source)) {}
    int value;
  };
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<picked>("local.picked")
              .constructor<int&>()
              .constructor<float&&>()
              .commit()
              .ok());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto type = registry.find_type<picked>();
  REQUIRE(type.constructions().size() == 2);
  CHECK(type.constructions()[0].parameters()[0].mode ==
        caors::meta::parameter_mode::mutable_reference);

  int input = 4;
  std::array borrowed{caors::arg(
      caors::meta::make_any_ref(caors::meta::resolve<decltype(input)>(*registry_owner), input))};
  const auto mutable_signature =
      type.constructions().match(caors::meta::construction_source::constructor, borrowed);
  REQUIRE(mutable_signature);
  auto first = mutable_signature.value().invoke(type, borrowed).value();
  REQUIRE(first.try_cast<const picked>());
  CHECK(first.try_cast<const picked>()->value == 5);
  CHECK(input == 5);

  const int readonly = 4;
  std::array rejected{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(readonly)>(*registry_owner), readonly))};
  CHECK_FALSE(type.constructions().match(caors::meta::construction_source::constructor, rejected));
  CHECK_FALSE(mutable_signature.value().invoke(type, rejected));
  CHECK(input == 5);

  auto movable = 12.0F;
  std::array moved{caors::meta::argument::move(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(movable)>(*registry_owner), movable))};
  const auto move_signature =
      type.constructions().match(caors::meta::construction_source::constructor, moved);
  REQUIRE(move_signature);
  auto second = move_signature.value().invoke(type, moved).value();
  REQUIRE(second.try_cast<const picked>());
  CHECK(second.try_cast<const picked>()->value == 12);
  CHECK(moved.front().try_cast<const float>() == &movable);
}

TEST_CASE("歧义的构造签名保留右值实参", "[meta][type_creation]") {
  struct picked {
    explicit picked(const int&) {}
  };
  caors::meta::registry_builder registry_builder;
  REQUIRE(registry_builder.type<picked>("local.ambiguous")
              .constructor<const int&>()
              .constructor<int&&>()
              .commit()
              .ok());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto movable = 7;
  std::array args{caors::meta::argument::move(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(movable)>(*registry_owner), movable))};
  const auto match = registry.find_type<picked>().constructions().match(
      caors::meta::construction_source::constructor, args);
  CHECK_FALSE(match);
  CHECK(match.is_ambiguous());
  CHECK(match.kind() == caors::meta::match_kind::ambiguous);
  CHECK(movable == 7);
}
