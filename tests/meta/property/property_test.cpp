// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
// 原测试文件：meta_property_property_view_describes_composite_traits_test.cpp

#include "caors/containers/string.h"
#include "caors/meta/cap/associative.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/tuple.h"
#include "caors/meta/cap/variant.h"
#include "caors/meta/error.h"
#include "caors/meta/property.h"
#include "caors/serialization/metadata.h"
#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

namespace {

struct unchecked_property_actor {
  int value = 7;
  const int readonly_value = 11;
};

} // namespace

TEST_CASE("属性直接借用保留只读限制并拒绝空宿主", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder.type<unchecked_property_actor>("caors.test.meta.unchecked_property_actor")
          .property<&unchecked_property_actor::value>("value")
          .property<&unchecked_property_actor::readonly_value>("readonly_value")
          .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.unchecked_property_actor");
  const auto value = require_property(reflected, "value");
  const auto readonly_value = require_property(reflected, "readonly_value");

  REQUIRE(value);
  REQUIRE(readonly_value);

  unchecked_property_actor object{};
  CHECK_FALSE(caors::meta::property{}.get_ref_unchecked(&object));
  CHECK_FALSE(value.get_ref_unchecked(static_cast<void*>(nullptr)));
  CHECK_FALSE(value.get_ref_unchecked(static_cast<const void*>(nullptr)));
  const caors::meta::any_ref mutable_ref = value.get_ref_unchecked(&object);
  REQUIRE(mutable_ref);
  REQUIRE(mutable_ref.try_cast<const int>() != nullptr);
  CHECK(mutable_ref.try_set(42));
  CHECK(object.value == 42);

  const unchecked_property_actor& const_object = object;
  const caors::meta::const_any_ref const_ref = value.get_ref_unchecked(&const_object);
  REQUIRE(const_ref);
  REQUIRE(const_ref.try_cast<const int>() != nullptr);
  CHECK(*const_ref.try_cast<const int>() == 42);
  static_assert(std::same_as<decltype(const_ref.data()), const void*>);

  CHECK_FALSE(readonly_value.get_ref_unchecked(&object));
  const auto readonly_ref = readonly_value.get_ref_unchecked(&const_object);
  REQUIRE(readonly_ref);
  REQUIRE(readonly_ref.try_cast<const int>() != nullptr);
  CHECK(*readonly_ref.try_cast<const int>() == 11);
  CHECK_FALSE(readonly_ref.writable());
}

TEST_CASE("meta - property view describes composite traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_property_owner(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.field_traits_owner");

  const caors::meta::property pair = require_property(reflected, "pair");
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>());
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(0).id() ==
        registered_type_id(test_registry, "i32"));
  CHECK(pair.get_type().capability<caors::meta::cap::tuple>().element_type(1).id() ==
        registered_type_id(test_registry, "caors.string"));

  const caors::meta::property tuple = require_property(reflected, "tuple");
  const auto tuple_shape = tuple.get_type().capability<caors::meta::cap::tuple>();
  REQUIRE(tuple_shape);
  CHECK(tuple_shape.element_type(2).id() == caors::type_id_of<float>());

  const caors::meta::property variant = require_property(reflected, "variant");
  const auto variant_shape = variant.get_type().capability<caors::meta::cap::variant>();
  REQUIRE(variant_shape);
  CHECK(variant_shape.alternative_type(2).id() == caors::type_id_of<float>());
}

// 原测试文件：meta_property_property_view_describes_property_layout_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view describes field layout", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<field_layout_actor>("caors.test.meta.field_layout_actor")
              .property<&field_layout_actor::health>("health")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.field_layout_actor");
  const caors::meta::property field = require_property(reflected, "health");

  CHECK(field.valid());
  CHECK(field.name() == "health");
  CHECK(field.get_type().id() == registered_type_id(test_registry, "f32"));
  CHECK(field.get_type().name() == "f32");
  CHECK(field.offset() == offsetof(field_layout_actor, health));
  CHECK(field.writable());
  CHECK(field.size() == sizeof(float));
  CHECK(field.alignment() == alignof(float));
}

TEST_CASE("含动态初始化容器的聚合无需构造宿主即可登记成员", "[meta][property]") {
  struct host {
    std::vector<int> items{1, 2, 3};
    int count = 3;
  };
  caors::meta::registry_builder builder;
  REQUIRE(builder.type<host>("test.dynamic").property<&host::count>("count").commit().ok());
  auto owner = builder.build().value();
  const auto field = owner.resolve<host>().find_property("count");
  REQUIRE(field);
  CHECK(field.offset() == 0);
  host object;
  REQUIRE(field.get_ref_unchecked(&object).try_set(42));
  CHECK(object.count == 42);
  CHECK(object.items.size() == 3);
}

TEST_CASE("非默认构造的宿主通过成员指针访问非首字段", "[meta][property]") {
  struct host {
    explicit host(int value) : health(value) {}
    int id = 7;
    int health;
  };

  caors::meta::registry_builder builder;
  REQUIRE(builder.type<host>("test.host").property<&host::health>("health").commit().ok());
  auto owner = builder.build().value();
  const auto field = owner.resolve<host>().find_property("health");
  REQUIRE(field);
  CHECK(field.offset() == 0);
  host object{42};
  REQUIRE(field.get_ref_unchecked(&object).try_set(99));
  CHECK(object.id == 7);
  CHECK(object.health == 99);
}

TEST_CASE("属性登记拒绝同一属性上的重复领域注解", "[meta]") {
  struct editor_range {
    int min;
    int max;
  };
  struct actor {
    int priority;
  };
  caors::meta::registry_builder registry_builder;
  auto builder = registry_builder.type<actor>("game.actor");
  builder.property<&actor::priority>("priority")(editor_range{0, 100}, editor_range{1, 100});
  CHECK(builder.commit() == caors::meta::registration_errc::duplicate_component);
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  CHECK_FALSE(registry.find_type<actor>());
}

TEST_CASE("指针属性保留原生身份，Optional 提供值能力", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_property_owner(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const auto owner = test_registry.find_type("caors.test.meta.field_traits_owner");
  CHECK(require_property(owner, "raw").get_type().id() == caors::type_id_of<int*>());
  CHECK(require_property(owner, "shared").get_type().id() ==
        caors::type_id_of<std::shared_ptr<int>>());
  CHECK(require_property(owner, "optional").get_type().capability<caors::meta::cap::optional>());
}

// 原测试文件：meta_property_property_view_describes_reference_traits_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view describes object ptr traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_property_owner(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.field_traits_owner");
  const caors::meta::property reference = require_property(reflected, "reference");

  CHECK(reference.get_type().valid());
  CHECK(reference.get_type().id() ==
        registered_type_id(test_registry, "caors.test.meta.reference"));
}

// 原测试文件：meta_property_property_view_describes_sequence_traits_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view describes sequence traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_property_owner(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.field_traits_owner");

  const caors::meta::property sequence = require_property(reflected, "sequence");
  CHECK(sequence.get_type().capability<caors::meta::cap::sequence>());
  CHECK(sequence.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));

  const caors::meta::property span = require_property(reflected, "span");
  CHECK(span.get_type().capability<caors::meta::cap::sequence>());
  CHECK(span.get_type().capability<caors::meta::cap::sequence>().element_type().id() ==
        registered_type_id(test_registry, "i32"));
}

// 原测试文件：meta_property_property_view_describes_value_and_enum_traits_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view describes value and enum traits", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  register_property_owner(test_registry_builder);
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected = test_registry.find_type("caors.test.meta.field_traits_owner");

  const caors::meta::property value = require_property(reflected, "value");
  CHECK(value.get_type().valid());
  CHECK(value.get_type().id() == registered_type_id(test_registry, "i32"));

  const caors::meta::property enumeration = require_property(reflected, "color");
  CHECK(enumeration.get_type().capability<caors::meta::cap::enumeration>());
  CHECK(enumeration.get_type().id() == registered_type_id(test_registry, "caors.test.meta.color"));
}

// 原测试文件：meta_property_property_view_reads_and_writes_property_values_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view reads and writes field values", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<read_write_actor>("caors.test.meta.read_write_actor")
              .property<&read_write_actor::id>("id")
              .property<&read_write_actor::health>("health")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.read_write_actor");
  const caors::meta::property id = require_property(reflected, "id");
  const caors::meta::property health = require_property(reflected, "health");

  read_write_actor instance{1, 25.0F};

  auto id_value = id.try_get<int>(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(id_value.has_value());
  CHECK(*id_value == 1);

  CHECK(id.try_set<int>(caors::meta::make_any_ref(reflected, instance), 42));
  CHECK(instance.id == 42);

  auto health_value = health.try_get<float>(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(health_value.has_value());
  CHECK(*health_value == 25.0F);

  CHECK(health.try_set<float>(caors::meta::make_any_ref(reflected, instance), 75.0F));
  CHECK(instance.health == 75.0F);

  CHECK_FALSE(id.try_get<float>(caors::meta::make_any_ref(reflected, instance)).has_value());
  CHECK_FALSE(id.try_get<int>(caors::meta::any_ref{}).has_value());
  CHECK_FALSE(id.try_set<float>(caors::meta::make_any_ref(reflected, instance), 1.0F));
  CHECK_FALSE(id.try_set<int>(caors::meta::any_ref{}, 1));
}

namespace {

struct accessor_property_actor {
  int health = 10;
  int level = 7;

  [[nodiscard]] int get_health() const noexcept { return health; }
  bool set_health(int value) noexcept {
    health = value;
    return true;
  }

  [[nodiscard]] const int& get_level() const noexcept { return level; }
};

struct failing_setter_property_actor {
  int value = 3;

  [[nodiscard]] int get_value() const noexcept { return value; }
  bool set_value(int) noexcept { return false; }
};

struct property_conversion_actor {
  int value = 0;
  bool enabled = false;
  double scale = 0.0;
};

enum class property_conversion_state {
  idle = 1,
  running = 2,
};

struct property_conversion_extended_actor {
  caors::string_name label{};
  caors::guid guid{};
  caors::guid type{};
  property_conversion_state state = property_conversion_state::idle;
};

struct serialized_alias_property_actor {
  int value = 0;
};

} // namespace

TEST_CASE("meta - property view supports getter setter properties", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder.type<accessor_property_actor>("caors.test.meta.accessor_property_actor")
          .property<&accessor_property_actor::get_health, &accessor_property_actor::set_health>(
              "health")
          .property<&accessor_property_actor::get_level>("level")
          .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.accessor_property_actor");
  const caors::meta::property health = require_property(reflected, "health");
  const caors::meta::property level = require_property(reflected, "level");

  accessor_property_actor instance{};

  CHECK(health.writable());
  caors::meta::any health_value = health.get_any(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(health_value.try_cast<const int>() != nullptr);
  CHECK(*health_value.try_cast<const int>() == 10);
  CHECK_FALSE(health.get_ref(caors::meta::make_any_ref(reflected, instance)));
  CHECK_FALSE(health.get_ref_unchecked(&instance));

  CHECK(health.try_set_any(caors::meta::make_any_ref(reflected, instance),
                           caors::meta::make_any<int>(42)));
  CHECK(instance.health == 42);
  CHECK_FALSE(health.try_set_any(caors::meta::make_any_ref(reflected, instance),
                                 caors::meta::make_any<float>(3.0F)));

  auto object = caors::meta::make_any_ref(reflected, instance);
  CHECK(object.get_type().find_property("health").try_set_any(object,
                                                              caors::meta::make_any<int>(64)));
  CHECK(instance.health == 64);
  CHECK(object.get_type().find_property("health").try_set_any(object,
                                                              caors::meta::make_any<int>(75)));
  CHECK(instance.health == 75);

  CHECK_FALSE(level.writable());
  CHECK_FALSE(level.get_ref(object));
  const auto level_ref = level.get_ref(object.as_const());
  REQUIRE(level_ref);
  REQUIRE(level_ref.try_cast<const int>() != nullptr);
  CHECK(*level_ref.try_cast<const int>() == 7);
  CHECK_FALSE(level.try_set_any(caors::meta::make_any_ref(reflected, instance),
                                caors::meta::make_any<int>(11)));
  CHECK_FALSE(
      object.get_type().find_property("level").try_set_any(object, caors::meta::make_any<int>(11)));
}

TEST_CASE("meta - property value write string parse conversion is explicit", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder
              .type<property_conversion_actor>("caors.test.meta.property_conversion_actor")
              .property<&property_conversion_actor::value>("value")
              .property<&property_conversion_actor::enabled>("enabled")
              .property<&property_conversion_actor::scale>("scale")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.property_conversion_actor");
  const caors::meta::property value = require_property(reflected, "value");
  const caors::meta::property enabled = require_property(reflected, "enabled");
  const caors::meta::property scale = require_property(reflected, "scale");

  property_conversion_actor instance{};
  caors::meta::any text = caors::meta::make_any<caors::string>("42");
  CHECK_FALSE(value.try_set_any(caors::meta::make_any_ref(reflected, instance), text));
  CHECK(instance.value == 0);

  caors::meta::property_write_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  CHECK(value.try_set_any(caors::meta::make_any_ref(reflected, instance), text, options));
  CHECK(instance.value == 42);

  auto object = caors::meta::make_any_ref(reflected, instance);
  CHECK(enabled.try_set_any(object, caors::meta::make_any<caors::string_name>("true"), options));
  CHECK(instance.enabled);

  CHECK(scale.try_set_any(object, caors::meta::make_any<caors::string>("3.5"), options));
  CHECK(instance.scale == 3.5);

  CHECK_FALSE(object.get_type().find_property("value").try_set_any(
      object, caors::meta::make_any<caors::string>("not-number"), options));
  CHECK(instance.value == 42);
}

TEST_CASE("meta - property value write keeps accessor write access explicit", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder
              .type<failing_setter_property_actor>("caors.test.meta.failing_setter_property_actor")
              .property<&failing_setter_property_actor::get_value,
                        &failing_setter_property_actor::set_value>("value")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::property value = require_property(
      require_reflected(test_registry, "caors.test.meta.failing_setter_property_actor"), "value");

  failing_setter_property_actor instance{};
  CHECK(value.writable());
  CHECK_FALSE(value.try_set_any(caors::meta::make_any_ref(value.get_declaring_type(), instance),
                                caors::meta::make_any<int>(9)));
  CHECK(instance.value == 3);

  const failing_setter_property_actor& readonly = instance;
  const auto readonly_ref =
      value.get_ref(caors::meta::make_any_ref(value.get_declaring_type(), readonly));
  CHECK_FALSE(readonly_ref.writable());
  static_assert(
      !std::convertible_to<decltype(caors::meta::make_any_ref(readonly)), caors::meta::any_ref>);
  CHECK(instance.value == 3);
}

TEST_CASE("meta - property value write string parse supports named scalars and enum", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto enum_builder = test_registry_builder.type<property_conversion_state>(
      "caors.test.meta.property_conversion_state");
  enum_builder.value("idle", property_conversion_state::idle)
      .value("running", property_conversion_state::running)
      .value("on", property_conversion_state::running);
  const caors::error enum_result = enum_builder.commit();
  REQUIRE((enum_result == caors::error{} ||
           enum_result == caors::meta::registration_errc::duplicate_id));

  REQUIRE(test_registry_builder
              .type<property_conversion_extended_actor>(
                  "caors.test.meta.property_conversion_extended_actor")
              .property<&property_conversion_extended_actor::label>("label")
              .property<&property_conversion_extended_actor::guid>("guid")
              .property<&property_conversion_extended_actor::type>("type")
              .property<&property_conversion_extended_actor::state>("state")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.property_conversion_extended_actor");
  property_conversion_extended_actor instance{};
  const auto object = caors::meta::make_any_ref(reflected, instance);

  caors::meta::property_write_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;

  CHECK(object.get_type().find_property("label").try_set_any(
      object, caors::meta::make_any<caors::string>("runtime.label"), options));
  CHECK(instance.label == "runtime.label");

  CHECK(object.get_type().find_property("guid").try_set_any(
      object, caors::meta::make_any<caors::string>("2f6d1f64-7a3a-4db2-9a2d-123456789abc"),
      options));
  CHECK(instance.guid.string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");

  CHECK(object.get_type().find_property("type").try_set_any(
      object, caors::meta::make_any<caors::string>("5ed39a97-7b20-4d87-86ac-e62a4a615b10"),
      options));
  CHECK(instance.type.string() == "5ed39a97-7b20-4d87-86ac-e62a4a615b10");

  CHECK(object.get_type().find_property("state").try_set_any(
      object, caors::meta::make_any<caors::string>("on"), options));
  CHECK(instance.state == property_conversion_state::running);

  CHECK(object.get_type().find_property("state").try_set_any(
      object, caors::meta::make_any<caors::string>("1"), options));
  CHECK(instance.state == property_conversion_state::idle);

  CHECK_FALSE(object.get_type().find_property("guid").try_set_any(
      object, caors::meta::make_any<caors::string>("not-guid"), options));
  CHECK(instance.guid.string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");
}

TEST_CASE("meta - serialization field alias does not become property name", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(
      test_registry_builder
          .type<serialized_alias_property_actor>("caors.test.meta.serialized_alias_property_actor")
          .property<&serialized_alias_property_actor::value>("value")(
              caors::serialization::field{.name = "v"})
          .metadata(caors::serialization::record{})
          .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type reflected =
      require_reflected(test_registry, "caors.test.meta.serialized_alias_property_actor");
  CHECK(reflected.find_property("value"));
  CHECK_FALSE(reflected.find_property("v"));

  const auto* record = reflected.metadata().find<caors::serialization::record>();
  REQUIRE(record);
  CHECK(record->policy == caors::serialization::record_policy::explicit_only);
  const auto property = reflected.find_property("value");
  REQUIRE(property);
  const auto* field = property.metadata().find<caors::serialization::field>();
  REQUIRE(field);
  CHECK(field->name == "v");
}

// 原测试文件：meta_property_property_view_rejects_writes_to_readonly_properties_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - property view rejects writes to readonly fields", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<readonly_actor>("caors.test.meta.readonly_actor")
              .property<&readonly_actor::id>("id")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::property id =
      require_property(require_reflected(test_registry, "caors.test.meta.readonly_actor"), "id");

  readonly_actor instance{};
  CHECK_FALSE(id.writable());

  auto id_value = id.try_get<int>(caors::meta::make_any_ref(id.get_declaring_type(), instance));
  REQUIRE(id_value.has_value());
  CHECK(*id_value == 7);
  CHECK_FALSE(id.try_set<int>(caors::meta::make_any_ref(id.get_declaring_type(), instance), 8));
}

// 原测试文件：meta_property_type_view_stores_and_finds_fields_test.cpp

#include "meta_property_test_support.h"

#include <vector>

using namespace test_meta;

TEST_CASE("meta - type view stores and finds fields", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  REQUIRE(test_registry_builder.type<stored_fields_actor>("caors.test.meta.stored_fields_actor")
              .property<&stored_fields_actor::id>("id")
              .property<&stored_fields_actor::health>("health")
              .commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type =
      require_reflected(test_registry, "caors.test.meta.stored_fields_actor");

  CHECK(type.valid());
  CHECK(type.properties().size() == 2);

  auto health = type.find_property("health");
  REQUIRE(health);
  CHECK(health.get_type().name() == "f32");
  CHECK_FALSE(type.find_property("missing"));
}
