// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_property_property_view_describes_composite_traits_test.cpp

#include "caors/meta/error.h"
#include "caors/meta/property_accessor.h"
#include "caors/serialization/metadata.h"
#include "meta_property_test_support.h"

using namespace test_meta;

namespace {

struct compiled_property_actor {
  int value = 7;
  const int readonly_value = 11;
};

} // namespace

TEST_CASE("meta - compiled property accessor hides node storage", "[meta]") {
  REQUIRE(
      caors::registration::type_<compiled_property_actor>("caors.test.meta.compiled_property_actor")
          .property("value", &compiled_property_actor::value)
          .property("readonly_value", &compiled_property_actor::readonly_value)
          .commit() == caors::error{});

  const caors::meta::type reflected = require_reflected("caors.test.meta.compiled_property_actor");
  const caors::meta::property_accessor value =
      caors::meta::compile_property_accessor(require_property(reflected, "value"));
  const caors::meta::property_accessor readonly_value =
      caors::meta::compile_property_accessor(require_property(reflected, "readonly_value"));

  REQUIRE(value);
  REQUIRE(readonly_value);
  CHECK_FALSE(caors::meta::compile_property_accessor(caors::meta::property{}));

  compiled_property_actor object{};
  const caors::meta::any_ref mutable_ref = value.get_ref(&object);
  REQUIRE(mutable_ref);
  REQUIRE(mutable_ref.try_get<int>() != nullptr);
  CHECK(mutable_ref.try_set(42));
  CHECK(object.value == 42);

  const compiled_property_actor& const_object = object;
  const caors::meta::any_ref const_ref = value.get_ref(&const_object);
  REQUIRE(const_ref);
  REQUIRE(const_ref.try_get<int>() != nullptr);
  CHECK(*const_ref.try_get<int>() == 42);
  CHECK_FALSE(const_ref.try_set(9));

  const caors::meta::any_ref readonly_ref = readonly_value.get_ref(&object);
  REQUIRE(readonly_ref);
  REQUIRE(readonly_ref.try_get<int>() != nullptr);
  CHECK(*readonly_ref.try_get<int>() == 11);
  CHECK_FALSE(readonly_ref.try_set(12));
}

TEST_CASE("meta - property view describes composite traits", "[meta]") {
  const caors::meta::type reflected = require_property_traits_owner_meta();

  const caors::meta::property pair = require_property(reflected, "pair");
  CHECK(pair.kind() == caors::meta::type_kind::pair);
  CHECK(pair.get_key_type().id() == registered_type_id("int"));
  CHECK(pair.get_value_type().id() == registered_type_id("caors.string"));

  const caors::meta::property tuple = require_property(reflected, "tuple");
  CHECK(tuple.kind() == caors::meta::type_kind::tuple);
  CHECK_FALSE(static_cast<bool>(tuple.get_key_type().id()));
  CHECK_FALSE(static_cast<bool>(tuple.get_value_type().id()));

  const caors::meta::property variant = require_property(reflected, "variant");
  CHECK(variant.kind() == caors::meta::type_kind::variant);
  CHECK_FALSE(static_cast<bool>(variant.get_key_type().id()));
  CHECK_FALSE(static_cast<bool>(variant.get_value_type().id()));
}

// 原测试文件：meta_property_property_view_describes_property_layout_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view describes field layout", "[meta]") {
  REQUIRE(caors::registration::type_<field_layout_actor>("caors.test.meta.field_layout_actor")
              .property("health", &field_layout_actor::health)
              .commit() == caors::error{});

  const caors::meta::type reflected = require_reflected("caors.test.meta.field_layout_actor");
  const caors::meta::property field = require_property(reflected, "health");

  CHECK(field.valid());
  CHECK(field.name() == "health");
  CHECK(field.get_type().id() == registered_type_id("float"));
  CHECK(field.get_type().name() == "float");
  CHECK(field.get_type().id() == registered_type_id("float"));
  CHECK(field.offset() == offsetof(field_layout_actor, health));
  CHECK(field.writable());
  CHECK(field.get_type().name() == "float");
  CHECK(field.size() == sizeof(float));
  CHECK(field.alignment() == alignof(float));
}

// 原测试文件：meta_property_property_view_exposes_builtin_schema_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

namespace {

struct schema_actor {
  caors::string format{};
  int priority = 0;
};

} // namespace

TEST_CASE("属性约束使用类型化 metadata 并保留旧登记的覆盖顺序", "[meta]") {
  REQUIRE(caors::registration::type_<schema_actor>("caors.test.meta.schema_actor")
              .property("format", &schema_actor::format, caors::meta::registration::required(),
                        caors::meta::registration::non_empty(),
                        caors::meta::registration::one_of({"json", "binary"}),
                        caors::meta::registration::default_value("json"))
              .property("priority", &schema_actor::priority,
                        caors::meta::registration::range(0, 100),
                        caors::meta::registration::range_min(1),
                        caors::meta::registration::default_value(10))
              .commit() == caors::error{});

  const caors::meta::type reflected = require_reflected("caors.test.meta.schema_actor");

  const caors::meta::property format = require_property(reflected, "format");
  namespace meta = caors::meta;
  const auto& annotations = format.metadata();
  REQUIRE(annotations.find<meta::property_required>());
  CHECK(annotations.find<meta::property_required>()->enabled);
  REQUIRE(annotations.find<meta::property_non_empty>());
  CHECK(annotations.find<meta::property_non_empty>()->enabled);
  const auto* choices = annotations.find<meta::property_choices>();
  REQUIRE(choices);
  const auto* allowed = choices->values.as_sequence();
  REQUIRE(allowed);
  REQUIRE(allowed->elements.size() == 2);
  REQUIRE(allowed->elements[0].content.as_string());
  REQUIRE(allowed->elements[1].content.as_string());
  CHECK(*allowed->elements[0].content.as_string() == "json");
  CHECK(*allowed->elements[1].content.as_string() == "binary");
  const auto* text = annotations.find<meta::property_default>();
  REQUIRE(text);
  REQUIRE(text->value.as_string());
  CHECK(*text->value.as_string() == "json");

  const auto& bounds = require_property(reflected, "priority").metadata();
  const auto* min = bounds.find<meta::property_minimum>();
  const auto* max = bounds.find<meta::property_maximum>();
  const auto* initial = bounds.find<meta::property_default>();
  REQUIRE(min);
  REQUIRE(max);
  REQUIRE(initial);
  REQUIRE(min->value.get_if<std::int64_t>());
  REQUIRE(max->value.get_if<std::int64_t>());
  REQUIRE(initial->value.get_if<std::int64_t>());
  CHECK(*min->value.get_if<std::int64_t>() == 1);
  CHECK(*max->value.get_if<std::int64_t>() == 100);
  CHECK(*initial->value.get_if<std::int64_t>() == 10);
  CHECK_FALSE(bounds.find<meta::property_required>());
}

// 原测试文件：meta_property_property_view_describes_indirect_wrapper_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view describes indirect wrapper traits", "[meta]") {
  const caors::meta::type reflected = require_property_traits_owner_meta();

  const caors::meta::property raw = require_property(reflected, "raw");
  CHECK(raw.kind() == caors::meta::type_kind::raw_pointer);
  CHECK(raw.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(raw.get_value_type().id() == registered_type_id("int"));
  CHECK(raw.indirect());
  CHECK(raw.nullable());

  const caors::meta::property unique = require_property(reflected, "unique");
  CHECK(unique.kind() == caors::meta::type_kind::wrapper);
  CHECK(unique.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(unique.get_value_type().id() == registered_type_id("int"));
  CHECK(unique.nullable());

  const caors::meta::property shared = require_property(reflected, "shared");
  CHECK(shared.kind() == caors::meta::type_kind::wrapper);
  CHECK(shared.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(shared.get_value_type().id() == registered_type_id("int"));
  CHECK(shared.nullable());

  const caors::meta::property weak = require_property(reflected, "weak");
  CHECK(weak.kind() == caors::meta::type_kind::wrapper);
  CHECK(weak.wrapper_semantics() == caors::meta::wrapper_semantics::unsupported);
  CHECK(weak.get_value_type().id() == registered_type_id("int"));
  CHECK(weak.nullable());

  const caors::meta::property optional = require_property(reflected, "optional");
  CHECK(optional.kind() == caors::meta::type_kind::wrapper);
  CHECK(optional.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(optional.get_value_type().id() == registered_type_id("int"));
  CHECK(optional.nullable());

  const caors::meta::property wrapper = require_property(reflected, "wrapper");
  CHECK(wrapper.kind() == caors::meta::type_kind::wrapper);
  CHECK(wrapper.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(wrapper.get_value_type().id() == registered_type_id("int"));
  CHECK_FALSE(wrapper.nullable());

  const caors::meta::property custom_inline = require_property(reflected, "custom_inline");
  CHECK(custom_inline.kind() == caors::meta::type_kind::wrapper);
  CHECK(custom_inline.wrapper_semantics() == caors::meta::wrapper_semantics::inline_value);
  CHECK(custom_inline.get_value_type().id() == registered_type_id("int"));
  CHECK_FALSE(custom_inline.nullable());
}

// 原测试文件：meta_property_property_view_describes_reference_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view describes object ptr traits", "[meta]") {
  const caors::meta::type reflected = require_property_traits_owner_meta();
  const caors::meta::property reference = require_property(reflected, "reference");

  CHECK(reference.kind() == caors::meta::type_kind::value);
  CHECK(reference.wrapper_semantics() == caors::meta::wrapper_semantics::none);
  CHECK(reference.get_value_type().id() ==
        registered_type_id("caors.test.meta.reference"));
  CHECK_FALSE(reference.nullable());
}

// 原测试文件：meta_property_property_view_describes_sequence_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view describes sequence traits", "[meta]") {
  const caors::meta::type reflected = require_property_traits_owner_meta();

  const caors::meta::property sequence = require_property(reflected, "sequence");
  CHECK(sequence.kind() == caors::meta::type_kind::sequence);
  CHECK(sequence.get_value_type().id() == registered_type_id("int"));
  CHECK(sequence.get_element_type().id() == registered_type_id("int"));
  CHECK(sequence.get_value_type().id() == registered_type_id("int"));

  const caors::meta::property span = require_property(reflected, "span");
  CHECK(span.kind() == caors::meta::type_kind::sequence);
  CHECK(span.get_value_type().id() == registered_type_id("int"));
}

// 原测试文件：meta_property_property_view_describes_value_and_enum_traits_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view describes value and enum traits", "[meta]") {
  const caors::meta::type reflected = require_property_traits_owner_meta();

  const caors::meta::property value = require_property(reflected, "value");
  CHECK(value.kind() == caors::meta::type_kind::value);
  CHECK(value.wrapper_semantics() == caors::meta::wrapper_semantics::none);
  CHECK(value.get_value_type().id() == registered_type_id("int"));
  CHECK(value.get_value_type().id() == registered_type_id("int"));
  CHECK_FALSE(value.indirect());
  CHECK_FALSE(value.nullable());

  const caors::meta::property enumeration = require_property(reflected, "color");
  CHECK(enumeration.kind() == caors::meta::type_kind::enumeration);
  CHECK(enumeration.get_value_type().id() == registered_type_id("caors.test.meta.color"));
  CHECK_FALSE(enumeration.nullable());
}

// 原测试文件：meta_property_property_view_reads_and_writes_property_values_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - property view reads and writes field values", "[meta]") {
  REQUIRE(caors::registration::type_<read_write_actor>("caors.test.meta.read_write_actor")
              .property("id", &read_write_actor::id)
              .property("health", &read_write_actor::health)
              .commit() == caors::error{});

  const caors::meta::type reflected = require_reflected("caors.test.meta.read_write_actor");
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
  caors::base::string_name label{};
  caors::guid guid{};
  caors::guid type{};
  property_conversion_state state = property_conversion_state::idle;
};

struct serialized_alias_property_actor {
  int value = 0;
};

} // namespace

TEST_CASE("meta - property view supports getter setter properties", "[meta]") {
  REQUIRE(
      caors::registration::type_<accessor_property_actor>("caors.test.meta.accessor_property_actor")
          .property("health", &accessor_property_actor::get_health,
                    &accessor_property_actor::set_health)
          .property_readonly("level", &accessor_property_actor::get_level)
          .commit() == caors::error{});

  const caors::meta::type reflected = require_reflected("caors.test.meta.accessor_property_actor");
  const caors::meta::property health = require_property(reflected, "health");
  const caors::meta::property level = require_property(reflected, "level");

  accessor_property_actor instance{};

  CHECK(health.writable());
  caors::meta::any health_value = health.get_any(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(health_value.try_get<int>() != nullptr);
  CHECK(*health_value.try_get<int>() == 10);
  CHECK_FALSE(health.get_ref(caors::meta::make_any_ref(reflected, instance)));

  CHECK(health.try_set_any(caors::meta::make_any_ref(reflected, instance),
                           caors::meta::any::from(42)));
  CHECK(instance.health == 42);
  CHECK_FALSE(health.try_set_any(caors::meta::make_any_ref(reflected, instance),
                                 caors::meta::any::from(3.0F)));

  auto object = caors::meta::make_any_ref(reflected, instance);
  CHECK(object.get_type().find_property("health").try_set_any(object, caors::any::from(64)));
  CHECK(instance.health == 64);
  CHECK(object.get_type().find_property("health").try_set_any(object, caors::meta::any::from(75)));
  CHECK(instance.health == 75);

  CHECK_FALSE(level.writable());
  const caors::meta::any_ref level_ref =
      level.get_ref(caors::meta::make_any_ref(reflected, instance));
  REQUIRE(level_ref);
  REQUIRE(level_ref.try_get<int>() != nullptr);
  CHECK(*level_ref.try_get<int>() == 7);
  CHECK_FALSE(level.try_set_any(caors::meta::make_any_ref(reflected, instance),
                                caors::meta::any::from(11)));
  CHECK_FALSE(object.get_type().find_property("level").try_set_any(object, caors::any::from(11)));
}

TEST_CASE("meta - property value write string parse conversion is explicit", "[meta]") {
  REQUIRE(caors::registration::type_<property_conversion_actor>(
              "caors.test.meta.property_conversion_actor")
              .property("value", &property_conversion_actor::value)
              .property("enabled", &property_conversion_actor::enabled)
              .property("scale", &property_conversion_actor::scale)
              .commit() == caors::error{});

  const caors::meta::type reflected =
      require_reflected("caors.test.meta.property_conversion_actor");
  const caors::meta::property value = require_property(reflected, "value");
  const caors::meta::property enabled = require_property(reflected, "enabled");
  const caors::meta::property scale = require_property(reflected, "scale");

  property_conversion_actor instance{};
  caors::meta::any text = caors::meta::any::from(caors::core::string{"42"});
  CHECK_FALSE(value.try_set_any(caors::meta::make_any_ref(reflected, instance), text));
  CHECK(instance.value == 0);

  caors::meta::property_write_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
  CHECK(value.try_set_any(caors::meta::make_any_ref(reflected, instance), text, options));
  CHECK(instance.value == 42);

  auto object = caors::meta::make_any_ref(reflected, instance);
  CHECK(object.get_type().find_property("enabled").try_set_any(
      object, caors::meta::any::from(caors::base::string_name{"true"}), options));
  CHECK(instance.enabled);

  CHECK(object.get_type().find_property("scale").try_set_any(
      object, caors::meta::any::from(caors::core::string{"3.5"}), options));
  CHECK(instance.scale == 3.5);

  CHECK_FALSE(object.get_type().find_property("value").try_set_any(
      object, caors::meta::any::from(caors::core::string{"not-number"}), options));
  CHECK(instance.value == 42);
}

TEST_CASE("meta - property value write keeps accessor write access explicit", "[meta]") {
  REQUIRE(caors::registration::type_<failing_setter_property_actor>(
              "caors.test.meta.failing_setter_property_actor")
              .property("value", &failing_setter_property_actor::get_value,
                        &failing_setter_property_actor::set_value)
              .commit() == caors::error{});

  const caors::meta::property value =
      require_property(require_reflected("caors.test.meta.failing_setter_property_actor"), "value");

  failing_setter_property_actor instance{};
  CHECK(value.writable());
  CHECK_FALSE(value.try_set_any(caors::meta::make_any_ref(value.get_owner_type(), instance),
                                caors::meta::any::from(9)));
  CHECK(instance.value == 3);

  const failing_setter_property_actor& readonly = instance;
  const auto readonly_ref =
      value.get_ref(caors::meta::make_any_ref(value.get_owner_type(), readonly));
  CHECK_FALSE(readonly_ref.writable());
  CHECK_FALSE(value.try_set_any(caors::meta::any_ref::from(readonly), caors::meta::any::from(9)));
  CHECK(instance.value == 3);
}

TEST_CASE("meta - property value write string parse supports named scalars and enum", "[meta]") {
  auto enum_builder = caors::registration::enum_<property_conversion_state>(
      "caors.test.meta.property_conversion_state");
  enum_builder.value("idle", property_conversion_state::idle)
      .value("running", property_conversion_state::running)
      .value("on", property_conversion_state::running);
  const caors::error enum_result = enum_builder.commit();
  REQUIRE((enum_result == caors::error{} ||
           enum_result == caors::meta::registration_errc::duplicate_id));

  REQUIRE(caors::registration::type_<property_conversion_extended_actor>(
              "caors.test.meta.property_conversion_extended_actor")
              .property("label", &property_conversion_extended_actor::label)
              .property("guid", &property_conversion_extended_actor::guid)
              .property("type", &property_conversion_extended_actor::type)
              .property("state", &property_conversion_extended_actor::state)
              .commit() == caors::error{});

  const caors::meta::type reflected =
      require_reflected("caors.test.meta.property_conversion_extended_actor");
  property_conversion_extended_actor instance{};
  const auto object = caors::meta::make_any_ref(reflected, instance);

  caors::meta::property_write_options options{};
  options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;

  CHECK(object.get_type().find_property("label").try_set_any(
      object, caors::meta::any::from(caors::core::string{"runtime.label"}), options));
  CHECK(instance.label == "runtime.label");

  CHECK(object.get_type().find_property("guid").try_set_any(
      object, caors::meta::any::from(caors::core::string{"2f6d1f64-7a3a-4db2-9a2d-123456789abc"}),
      options));
  CHECK(instance.guid.string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");

  CHECK(object.get_type().find_property("type").try_set_any(
      object, caors::meta::any::from(caors::core::string{"5ed39a97-7b20-4d87-86ac-e62a4a615b10"}),
      options));
  CHECK(instance.type.string() == "5ed39a97-7b20-4d87-86ac-e62a4a615b10");

  CHECK(object.get_type().find_property("state").try_set_any(
      object, caors::meta::any::from(caors::core::string{"on"}), options));
  CHECK(instance.state == property_conversion_state::running);

  CHECK(object.get_type().find_property("state").try_set_any(
      object, caors::meta::any::from(caors::core::string{"1"}), options));
  CHECK(instance.state == property_conversion_state::idle);

  CHECK_FALSE(object.get_type().find_property("guid").try_set_any(
      object, caors::meta::any::from(caors::core::string{"not-guid"}), options));
  CHECK(instance.guid.string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");
}

TEST_CASE("meta - serialization field alias does not become property name", "[meta]") {
  REQUIRE(caors::registration::type_<serialized_alias_property_actor>(
              "caors.test.meta.serialized_alias_property_actor")
              .property("value", &serialized_alias_property_actor::value,
                        caors::serialization::field{.name = "v"})
              .metadata(caors::serialization::record{})
              .commit() == caors::error{});

  const caors::meta::type reflected =
      require_reflected("caors.test.meta.serialized_alias_property_actor");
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

using namespace test_meta;

TEST_CASE("meta - property view rejects writes to readonly fields", "[meta]") {
  REQUIRE(caors::registration::type_<readonly_actor>("caors.test.meta.readonly_actor")
              .property("id", &readonly_actor::id)
              .commit() == caors::error{});

  const caors::meta::property id =
      require_property(require_reflected("caors.test.meta.readonly_actor"), "id");

  readonly_actor instance{};
  CHECK_FALSE(id.writable());

  auto id_value = id.try_get<int>(caors::meta::make_any_ref(id.get_owner_type(), instance));
  REQUIRE(id_value.has_value());
  CHECK(*id_value == 7);
  CHECK_FALSE(id.try_set<int>(caors::meta::make_any_ref(id.get_owner_type(), instance), 8));
}

// 原测试文件：meta_property_type_view_stores_and_finds_fields_test.cpp

#include "meta_property_test_support.h"

using namespace test_meta;

TEST_CASE("meta - type view stores and finds fields", "[meta]") {
  REQUIRE(caors::registration::type_<stored_fields_actor>("caors.test.meta.stored_fields_actor")
              .property("id", &stored_fields_actor::id)
              .property("health", &stored_fields_actor::health)
              .commit() == caors::error{});

  const caors::meta::type type = require_reflected("caors.test.meta.stored_fields_actor");

  CHECK(type.valid());
  CHECK(type.property_count() == 2);

  auto health = type.find_property("health");
  REQUIRE(health);
  CHECK(health.get_type().name() == "float");
  CHECK_FALSE(type.find_property("missing"));
}
