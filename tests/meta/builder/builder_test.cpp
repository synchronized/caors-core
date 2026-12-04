// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_builder_meta_type_builder_commits_complete_type_record_test.cpp

#include "caors/config.h"
#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "meta_type_builder_test_support.h"

#include <array>
#include <memory>
#include <span>

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - registration builder commits complete type data once", "[meta]") {
  const auto guid = caors::guid::parse("2f7cc996-e0bc-4b61-85ea-b0263b876081");
  REQUIRE(guid.has_value());

  auto builder = caors::registration::type_<stable_builder_type>("caors.test.type.stable_builder");
  builder.guid(*guid);
  REQUIRE(builder.commit() == caors::error{});

  const caors::meta::type type = builder.get();
  REQUIRE(type);
  CHECK(type.guid() == *guid);

  const caors::any value = caors::any::default_construct(type);
  REQUIRE(value.valid());
  CHECK(value.size() == sizeof(stable_builder_type));
  CHECK(value.alignment() == alignof(stable_builder_type));

  auto duplicate =
      caors::registration::type_<stable_builder_type>("caors.test.type.stable_builder");
  duplicate.guid(*guid);
  CHECK(duplicate.commit() == caors::error{caors::meta::registration_errc::duplicate_id});
  CHECK(caors::meta::find<stable_builder_type>().guid() == *guid);
}

// 原测试文件：meta_type_builder_meta_type_builder_without_name_does_not_register_type_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - builder without name does not register type", "[meta]") {
  auto builder = caors::registration::type_<lazy_meta_builder_type>("");
  CHECK(builder.commit() == caors::error{caors::meta::registration_errc::invalid_argument});
  CHECK(caors::meta::resolve<lazy_meta_builder_type>());
  CHECK_FALSE(caors::meta::resolve<lazy_meta_builder_type>().registered());
  CHECK_FALSE(caors::meta::find<lazy_meta_builder_type>());
}

// 原测试文件：meta_type_builder_meta_type_explicit_type_access_does_not_create_missing_types_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - resolve creates unregistered static views", "[meta]") {
  const caors::meta::type missing = caors::meta::resolve<missing_find_type>();
  REQUIRE(missing);
  CHECK_FALSE(missing.registered());
  CHECK_FALSE(caors::meta::find<missing_find_type>());

  auto builder = caors::registration::type_<explicit_find_type>("caors.test.type.explicit_find");
  REQUIRE(builder.commit() == caors::error{});
  const caors::meta::type type = builder.get();
  REQUIRE(type.valid());
  CHECK(type.registered());

  const caors::meta::type found = caors::meta::find<explicit_find_type>();
  REQUIRE(found.valid());
  CHECK(found.registered());
  CHECK(found.id() == type.id());
}

// 原测试文件：meta_type_builder_meta_type_fluent_builder_registers_name_and_guid_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - fluent builder registers name and guid", "[meta]") {
  const auto guid = caors::guid::parse("d2953377-4ffc-4c81-aeef-7e020272a536");
  REQUIRE(guid.has_value());

  auto builder = caors::registration::type_<fluent_meta_type>("caors.test.type.fluent_meta");
  builder.guid(*guid);

  REQUIRE(builder.commit() == caors::error{});
  const caors::meta::type type = builder.get();
  REQUIRE(type);
  CHECK(type.name() == "caors.test.type.fluent_meta");
  CHECK(type.guid() == *guid);
  CHECK(caors::meta::find<fluent_meta_type>().id() == type.id());
  CHECK(caors::meta::find(*guid).id() == type.id());
}

TEST_CASE("meta type - class builder registers fields and methods", "[meta]") {
  auto builder =
      caors::registration::type_<reflected_meta_actor>("caors.test.meta.reflected_actor");
  builder.metadata("category", "gameplay").metadata("display_name", "Actor");
  builder
      .property("health", &reflected_meta_actor::health,
                caors::meta::registration::metadata("display", "Health"))
      .method("add_health", &reflected_meta_actor::add_health,
              caors::meta::registration::metadata("scriptable", true));

  REQUIRE(builder.commit() == caors::error{});

  const caors::meta::type type = caors::meta::find<reflected_meta_actor>();
  REQUIRE(type);
  CHECK(type.property_count() == 1);
  CHECK(type.method_count() == 1);
  const caors::string_name category_key{"category"};
  CHECK_FALSE(caors::meta::type{}.metadata().find(category_key));
  const auto* category = type.metadata().find(category_key);
  REQUIRE(category);
  const auto* type_names = type.metadata().find<caors::meta::metadata_map>();
  REQUIRE(type_names);
  REQUIRE(type_names->contains(category_key));
  CHECK(&type_names->at(category_key) == category);
  CHECK(*category->as_string() == "gameplay");
  const caors::string_name display_name_key{"display_name"};
  REQUIRE(type.metadata().find(display_name_key) != nullptr);
  CHECK(*type.metadata().find(display_name_key)->as_string() == "Actor");

  const caors::meta::property health = type.find_property("health");
  REQUIRE(health);
  CHECK(health.name() == "health");
  CHECK(health.get_owner_type().id() == type.id());
  CHECK(health.get_type().id() == caors::meta::id_of<int>());
  const caors::string_name display_key{"display"};
  CHECK_FALSE(health.metadata().find(category_key));
  REQUIRE(health.metadata().find(display_key) != nullptr);
  const auto* health_names = health.metadata().find<caors::meta::metadata_map>();
  REQUIRE(health_names);
  REQUIRE(health_names->contains(display_key));
  CHECK(&health_names->at(display_key) == health.metadata().find(display_key));
  CHECK(*health.metadata().find(display_key)->as_string() == "Health");

  reflected_meta_actor actor{};
  CHECK(health.try_set(caors::meta::make_any_ref(type, actor), 20));
  CHECK(actor.health == 20);

  const caors::meta::method add_health = type.find_method("add_health").single();
  REQUIRE(add_health);
  CHECK(add_health.parameter_count() == 1);
  const caors::string_name scriptable_key{"scriptable"};
  REQUIRE(add_health.metadata().find(scriptable_key) != nullptr);
  const auto* add_health_names = add_health.metadata().find<caors::meta::metadata_map>();
  REQUIRE(add_health_names);
  REQUIRE(add_health_names->contains(scriptable_key));
  CHECK(&add_health_names->at(scriptable_key) == add_health.metadata().find(scriptable_key));
  CHECK(*add_health.metadata().find(scriptable_key)->get_if<bool>());

  int delta = 5;
  std::array<caors::argument, 1> arguments{caors::arg(delta)};
  const caors::meta::invoke_result result =
      add_health.invoke(caors::meta::make_any_ref(type, actor),
                        std::span<const caors::argument>{arguments.data(), arguments.size()});
  REQUIRE(result.has_value());
  REQUIRE(result.try_get<int>() != nullptr);
  CHECK(*result.try_get<int>() == 25);
  CHECK(actor.health == 25);
}

TEST_CASE("meta enum - builder registers values and metadata", "[meta]") {
  struct editor_hidden {};
  auto builder =
      caors::registration::enum_<reflected_meta_state>("caors.test.meta.reflected_state");
  builder(caors::registration::value("idle", reflected_meta_state::idle),
          caors::registration::value("running", reflected_meta_state::running))
      .value("hidden", reflected_meta_state::hidden)(
          editor_hidden{}, caors::meta::registration::metadata("editor_hidden", true));

  REQUIRE(builder.commit() == caors::error{});
  REQUIRE(builder.succeeded());

  const caors::meta::type type = caors::meta::find<reflected_meta_state>();
  REQUIRE(type);
  CHECK(type.kind() == caors::meta::type_kind::enumeration);
  auto values = type.capability<caors::meta::cap::enumeration>();
  REQUIRE(values);
  REQUIRE(values.entries().size() == 3);
  const auto* idle = values.find("idle");
  REQUIRE(idle);
  CHECK(idle->value == caors::meta::cap::enumeration_number{std::int64_t{1}});
  const auto* running = values.find(std::int64_t{2});
  REQUIRE(running);
  CHECK(running->name == "running");
  const auto& hidden = values.entries()[2];
  CHECK(hidden.name == "hidden");
  REQUIRE(hidden.metadata().find<editor_hidden>());
  CHECK_FALSE(idle->metadata().find<editor_hidden>());
  CHECK_FALSE(idle->metadata().find(caors::string_name{"editor_hidden"}));
  const auto* flag = hidden.metadata().find(caors::string_name{"editor_hidden"});
  REQUIRE(flag);
  CHECK(*flag->get_if<bool>());
}

TEST_CASE("meta enum - builder rejects duplicate value names", "[meta]") {
  auto builder =
      caors::registration::enum_<duplicate_meta_state>("caors.test.meta.duplicate_state");
  builder.value("same", duplicate_meta_state::first);
  REQUIRE(builder.succeeded());

  const auto duplicate = builder.value("same", duplicate_meta_state::second);
  CHECK(duplicate.result() == caors::error{caors::meta::registration_errc::duplicate_name});
  CHECK(builder.commit() == caors::error{caors::meta::registration_errc::duplicate_name});
  CHECK_FALSE(caors::meta::find<duplicate_meta_state>());
}

namespace {
struct annotated_sample {
  int field;
  int other;
};
struct label {
  int value;
};
struct immovable_label {
  explicit immovable_label(int v) : value(v) {}
  immovable_label(const immovable_label&) = delete;
  int value;
};
} // namespace

TEST_CASE("冻结注册的属性约束按端点登记并保留显式 null 默认值", "[meta][registry]") {
  using namespace caors;
  namespace reg = caors::meta::registration;
  meta::registry_builder builder;
  auto entry =
      builder.type<annotated_sample>(guid::literal("ab9a662d-b7cf-4b58-8114-c703d413bd04"));
  auto first = entry.property<&annotated_sample::field>("first");
  SECTION("组合范围与单独登记的端点可以按相同类型查询") {
    first(reg::range(1, 4), reg::required(false), reg::default_value(meta::metadata_value{}));
    REQUIRE_FALSE(
        entry.property<&annotated_sample::other>("other")(reg::range_max(4), reg::range_min(1))
            .commit());
    auto registry = builder.build().value();
    auto type = registry.resolve<annotated_sample>();
    for (const auto name : {"first", "other"}) {
      const auto& annotations = type.find_property(name).metadata();
      const auto* min = annotations.find<meta::property_minimum>();
      const auto* max = annotations.find<meta::property_maximum>();
      REQUIRE(min);
      REQUIRE(max);
      REQUIRE(min->value.get_if<std::int64_t>());
      REQUIRE(max->value.get_if<std::int64_t>());
      CHECK(*min->value.get_if<std::int64_t>() == 1);
      CHECK(*max->value.get_if<std::int64_t>() == 4);
    }
    const auto& annotations = type.find_property("first").metadata();
    REQUIRE(annotations.find<meta::property_required>());
    CHECK_FALSE(annotations.find<meta::property_required>()->enabled);
    REQUIRE(annotations.find<meta::property_default>());
    CHECK(annotations.find<meta::property_default>()->value.kind() == caors::core::value_kind::null);
    CHECK_FALSE(type.find_property("other").metadata().find<meta::property_default>());
  }
  SECTION("重复上界使整份类型提交失败") {
    auto status = first(reg::range_max(8), reg::range(1, 4)).commit();
    CHECK(status == meta::registration_errc::duplicate_component);
    auto registry = builder.build().value();
    CHECK_FALSE(registry.resolve<annotated_sample>().registered());
  }
}

TEST_CASE("类型和属性分别拥有原生注解，同一目标重复登记拒绝整个类型", "[meta][registry]") {
  using namespace caors;
  constexpr auto id = guid::literal("4aebb860-d359-4893-a475-4108ab500625");
  meta::registry_builder builder;
  auto entry = builder.type<annotated_sample>(id);
  entry.metadata(label{1}).emplace_metadata<immovable_label>(3);
  SECTION("冻结后按归一化类型读取所属目标") {
    auto first = entry.property<&annotated_sample::field>("field");
    auto second = first.property<&annotated_sample::other>("other");
    second(label{4});
    REQUIRE_FALSE(first(label{2}).commit());
    auto registry = builder.build().value();
    const auto type = registry.resolve<annotated_sample>();
    const auto property = type.find_property("field");
    const auto* on_type = type.metadata().find<const label&>();
    const auto* on_property = property.metadata().find<label>();
    REQUIRE(on_type);
    REQUIRE(on_property);
    CHECK(on_type->value == 1);
    CHECK(on_property->value == 2);
    const auto other_property = type.find_property("other");
    REQUIRE(other_property.metadata().find<label>());
    CHECK(other_property.metadata().find<label>()->value == 4);
    CHECK(first(label{9}).commit() == meta::registration_errc::invalid_argument);
    CHECK(on_property->value == 2);
    REQUIRE(type.metadata().find<immovable_label>());
    CHECK(type.metadata().find<immovable_label>()->value == 3);
    CHECK_FALSE(property.metadata().find<immovable_label>());
    CHECK_FALSE(meta::property{}.metadata().find<label>());
    CHECK_FALSE(meta::method{}.metadata().find<label>());
    meta::registry_builder next;
    auto other = next.build().value();
    CHECK_FALSE(other.resolve<annotated_sample>().metadata().find<label>());
    return;
  }
  SECTION("重复类型注解") { entry.metadata(label{2}); }
#if CAORS_HAS_EXCEPTIONS
  SECTION("注解构造抛出后拒绝发布已经写入的条目") {
    struct copy_error {};
    struct throwing_annotation {
      throwing_annotation() = default;
      throwing_annotation(const throwing_annotation&) { throw copy_error{}; }
    } annotation;
    auto property = entry.property<&annotated_sample::field>("field");
    REQUIRE_THROWS_AS(property(label{2}, annotation), copy_error);
    CHECK(entry.commit() == meta::registration_errc::invalid_argument);
    CHECK_FALSE(builder.build().value().resolve<annotated_sample>().registered());
    return;
  }
#endif
  SECTION("代理保留声明的首个错误") {
    auto invalid = entry.property<&annotated_sample::field>("");
    invalid(label{2}).property<&annotated_sample::other>("other")(label{3});
    CHECK(entry.commit() == meta::registration_errc::invalid_field);
    CHECK_FALSE(builder.build().value().resolve<annotated_sample>().registered());
    return;
  }
  SECTION("重复属性注解") { entry.property<&annotated_sample::field>("field", label{2}, label{3}); }
  CHECK(entry.commit() == meta::registration_errc::duplicate_component);
  auto registry = builder.build().value();
  CHECK_FALSE(registry.resolve<annotated_sample>().registered());
}

namespace {
struct method_sample {
  int n = 1;
  int update() const { return n; }
  int update(int delta) { return n += delta; }
  void reset() { n = 0; }
};
constexpr auto read_update = static_cast<int (method_sample::*)() const>(&method_sample::update);
constexpr auto add_update = static_cast<int (method_sample::*)(int)>(&method_sample::update);
} // namespace

TEST_CASE("默认参数独立于来源注册代并支持重复只读借用", "[meta][registry][method-default]") {
  using namespace caors;
  struct payload {
    std::unique_ptr<int> number = std::make_unique<int>(73);
  };
  struct receiver {
    const payload& read(const payload& fallback) const { return fallback; }
  };
  meta::registry_builder builder;
  auto entry = builder.type<receiver>({});
  const int* owned_number = nullptr;
  {
    meta::registry_builder source;
    REQUIRE_FALSE(source.type<payload>({}).commit());
    const auto registry = source.build().value();
    auto owned = meta::any::default_construct(registry.resolve<payload>());
    REQUIRE(owned.try_get<payload>());
    owned_number = owned.try_get<payload>()->number.get();
    entry.method<&receiver::read>("read")(meta::registration::parameter_name("fallback"),
                                          meta::registration::default_argument(std::move(owned)));
  }
  REQUIRE_FALSE(entry.commit());
  REQUIRE_FALSE(builder.type<payload>({}).commit());
  const auto registry = builder.build().value();
  const auto type = registry.resolve<receiver>();
  receiver object;
  const auto host = meta::make_any_ref(type, object);
  const auto methods = type.find_method("read");
  const meta::argument_match_options options{.allow_default_arguments = true,
                                             .allow_named_arguments = true};
  const payload* frozen_default = nullptr;
  auto check = [&](auto args) {
    REQUIRE(methods.resolve(args, options));
    auto result = methods.invoke(host, args, options);
    REQUIRE(result.has_reference());
    CHECK_FALSE(result.ref());
    CHECK(result.const_ref().get_type().same_context_type(registry.resolve<payload>()));
    const auto* borrowed = result.try_get<payload>();
    REQUIRE(borrowed);
    CHECK(borrowed->number.get() == owned_number);
    if (frozen_default)
      CHECK(borrowed == frozen_default);
    frozen_default = borrowed;
    CHECK(*result.try_get<payload>()->number == 73);
  };
  check(std::span<const meta::argument>{});
  check(std::span<const meta::named_argument>{});
}

TEST_CASE("方法代理按声明定位重载，追加声明后仍可写入各自的注解", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto entry = builder.type<method_sample>(guid::literal("10d67711-1133-466f-86eb-89fa60238535"));
  auto read = entry.property<&method_sample::n>("n").method<read_update>("update");
  auto add = read.method<add_update>("update");
  auto reset = add.method<&method_sample::reset>("reset");

  SECTION("同名重载分别保留注解、参数选项和调用行为") {
    reset(label{3});
    add(meta::registration::parameter_name("delta"), meta::registration::default_argument(4),
        label{2});
    REQUIRE_FALSE(read(label{1}).commit());
    auto registry = builder.build().value();
    auto type = registry.resolve<method_sample>();
    const auto methods = type.find_method("update");
    REQUIRE(methods.overload_count() == 2);
    const auto getter = methods.overload_at(0);
    const auto setter = methods.overload_at(1);
    const auto reset_method = type.find_method("reset").single();
    REQUIRE(getter.metadata().find<label>());
    REQUIRE(setter.metadata().find<label>());
    REQUIRE(reset_method.metadata().find<label>());
    CHECK(getter.metadata().find<label>()->value == 1);
    CHECK(setter.metadata().find<label>()->value == 2);
    CHECK(reset_method.metadata().find<label>()->value == 3);
    CHECK(setter.get_parameter_name(0) == "delta");
    CHECK_FALSE(setter.metadata().find<meta::registration::method_parameter_name_entry>());
    method_sample sample;
    const auto host = meta::make_any_ref(type, sample);
    const auto updated =
        setter.invoke(host, std::span<const meta::argument>{}, {.allow_default_arguments = true});
    REQUIRE(updated.try_get<int>());
    CHECK(*updated.try_get<int>() == 5);
    const auto current = getter.invoke(host);
    REQUIRE(current.try_get<int>());
    CHECK(*current.try_get<int>() == 5);
    return;
  }

  meta::registration_errc expected = meta::registration_errc::invalid_field;
  SECTION("同一重载的重复注解拒绝整个类型") {
    read(label{1});
    read(label{2});
    expected = meta::registration_errc::duplicate_component;
  }
  SECTION("重复方法签名保留首个错误") {
    entry.method<add_update>("update")(label{1}).method<read_update>("");
    expected = meta::registration_errc::duplicate_method;
  }
  SECTION("无参重载拒绝参数名") { read(meta::registration::parameter_name("delta")); }
  SECTION("默认值的类型必须匹配所选重载") { add(meta::registration::default_argument(false)); }
  SECTION("方法名不能为空") { add.method<add_update>("")(label{1}); }
  CHECK(entry.commit() == expected);
  CHECK_FALSE(builder.build().value().resolve<method_sample>().registered());
}
