// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：meta_type_builder_meta_type_builder_commits_complete_type_data_test.cpp

#include "caors/config.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/error.h"
#include "caors/meta/registry_builder.h"
#include "meta_type_builder_test_support.h"

#include <array>
#include <memory>
#include <memory_resource>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

using namespace caors::tests::meta_type_builder;

TEST_CASE("元数据查询遵循集合只读性", "[meta]") {
  caors::meta::metadata_set annotations;
  REQUIRE(annotations.emplace<int>(42).ok());
  auto* entry = annotations.find<int>();
  REQUIRE(entry);
  *entry = 7;
  const auto& read_only = std::as_const(annotations);
  static_assert(std::is_same_v<decltype(read_only.find<int>()), const int*>);
  CHECK(read_only.find<int>() == entry);
  CHECK(*read_only.find<int>() == 7);
}

TEST_CASE("meta type - registration builder commits complete type data once", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const auto guid = caors::guid::parse("2f7cc996-e0bc-4b61-85ea-b0263b876081");
  REQUIRE(guid.has_value());

  auto builder = test_registry_builder.type<stable_builder_type>(caors::stable_type_id{*guid},
                                                                 "caors.test.type.stable_builder");
  REQUIRE(builder.commit() == caors::error{});

  auto duplicate = test_registry_builder.type<stable_builder_type>(
      caors::stable_type_id{*guid}, "caors.test.type.stable_builder");
  CHECK(duplicate.commit() == caors::error{caors::meta::registration_errc::duplicate_id});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<stable_builder_type>();
  REQUIRE(type);
  CHECK(type.stable_id().value() == *guid);

  const caors::any value = caors::meta::make_any(type);
  REQUIRE(value.valid());
  CHECK(value.size() == sizeof(stable_builder_type));
  CHECK(value.alignment() == alignof(stable_builder_type));

  CHECK(test_registry.find_type<stable_builder_type>().stable_id().value() == *guid);
}

// 原测试文件：meta_type_builder_meta_type_builder_without_name_does_not_register_type_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - builder without name does not register type", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder = test_registry_builder.type<lazy_meta_builder_type>("");
  CHECK(builder.commit() == caors::error{caors::meta::registration_errc::invalid_argument});
  CHECK(caors::meta::resolve<lazy_meta_builder_type>());
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<lazy_meta_builder_type>());
}

// 原测试文件：meta_type_builder_meta_type_explicit_type_access_does_not_create_missing_types_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - resolve creates unregistered static views", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const caors::meta::type missing = caors::meta::resolve<missing_find_type>();
  REQUIRE(missing);
  auto builder = test_registry_builder.type<explicit_find_type>("caors.test.type.explicit_find");
  REQUIRE(builder.commit() == caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<missing_find_type>());

  const caors::meta::type type = test_registry.find_type<explicit_find_type>();
  REQUIRE(type.valid());
  CHECK(type.valid());

  const caors::meta::type found = test_registry.find_type<explicit_find_type>();
  REQUIRE(found.valid());
  CHECK(found.valid());
  CHECK(found.id() == type.id());
}

// 原测试文件：meta_type_builder_meta_type_fluent_builder_registers_name_and_guid_test.cpp

#include "meta_type_builder_test_support.h"

using namespace caors::tests::meta_type_builder;
TEST_CASE("meta type - fluent builder registers name and guid", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  const auto guid = caors::guid::parse("d2953377-4ffc-4c81-aeef-7e020272a536");
  REQUIRE(guid.has_value());

  auto builder = test_registry_builder.type<fluent_meta_type>(caors::stable_type_id{*guid},
                                                              "caors.test.type.fluent_meta");

  REQUIRE(builder.commit() == caors::error{});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<fluent_meta_type>();
  REQUIRE(type);
  CHECK(type.name() == "caors.test.type.fluent_meta");
  CHECK(type.stable_id().value() == *guid);
  CHECK(test_registry.find_type<fluent_meta_type>().id() == type.id());
  CHECK(test_registry.find_type(caors::stable_type_id{*guid}).id() == type.id());
}

namespace {
struct category {
  std::string_view text;
};
struct display_name {
  std::string_view text;
};
struct scriptable {};
} // namespace

TEST_CASE("meta type - class builder registers fields and methods", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder =
      test_registry_builder.type<reflected_meta_actor>("caors.test.meta.reflected_actor");
  builder.metadata(category{"gameplay"}).metadata(display_name{"Actor"});
  builder.property<&reflected_meta_actor::health>("health")(display_name{"Health"})
      .method<&reflected_meta_actor::add_health>("add_health")(scriptable{});

  REQUIRE(builder.commit() == caors::error{});

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<reflected_meta_actor>();
  REQUIRE(type);
  CHECK(type.properties().size() == 1);
  CHECK(type.methods().size() == 1);
  CHECK_FALSE(caors::meta::type{}.metadata().find<category>());
  REQUIRE(type.metadata().find<category>());
  CHECK(type.metadata().find<category>()->text == "gameplay");
  REQUIRE(type.metadata().find<display_name>());
  CHECK(type.metadata().find<display_name>()->text == "Actor");

  const caors::meta::property health = type.find_property("health");
  REQUIRE(health);
  CHECK(health.name() == "health");
  CHECK(health.get_owner_type().id() == type.id());
  CHECK(health.get_type().id() == caors::type_id_of<int>());
  CHECK_FALSE(health.metadata().find<category>());
  REQUIRE(health.metadata().find<display_name>());
  CHECK(health.metadata().find<display_name>()->text == "Health");

  reflected_meta_actor actor{};
  CHECK(health.try_set(caors::meta::make_any_ref(type, actor), 20));
  CHECK(actor.health == 20);

  const caors::meta::method add_health = type.find_overloads("add_health").single();
  REQUIRE(add_health);
  CHECK(add_health.parameter_count() == 1);
  REQUIRE(add_health.metadata().find<scriptable>());

  int delta = 5;
  std::array<caors::argument, 1> arguments{caors::arg(caors::meta::make_any_ref(
      caors::meta::resolve<decltype(delta)>(*test_registry_owner), delta))};
  const caors::meta::invoke_result result =
      add_health.invoke(caors::meta::make_any_ref(type, actor),
                        std::span<const caors::argument>{arguments.data(), arguments.size()});
  REQUIRE(result.has_value());
  REQUIRE(result.try_cast<const int>() != nullptr);
  CHECK(*result.try_cast<const int>() == 25);
  CHECK(actor.health == 25);
}

TEST_CASE("重复的具名注解使登记失败并保留第一个错误", "[meta]") {
  using namespace caors;
  struct sample {
    void action(int) {}
  };
  meta::registry_builder registry_builder;
  auto builder = registry_builder.type<sample>("test.duplicate_annotation");
  SECTION("类型") { builder.metadata(category{"first"}).metadata(category{"second"}); }
  SECTION("方法与参数选项混合") {
    builder.method<&sample::action>("action")(scriptable{}, scriptable{},
                                              meta::registration::parameter_name("amount"));
  }
  CHECK(builder.commit() == meta::registration_errc::duplicate_component);
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  CHECK_FALSE(registry.find_type<sample>());
}

TEST_CASE("meta enum - builder registers values and metadata", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  struct editor_hidden {};
  auto builder =
      test_registry_builder.type<reflected_meta_state>("caors.test.meta.reflected_state");
  builder.value("idle", reflected_meta_state::idle)
      .value("running", reflected_meta_state::running)
      .value("hidden", reflected_meta_state::hidden)(editor_hidden{})
      .metadata(category{"state"});

  REQUIRE(builder.commit() == caors::error{});
  REQUIRE(builder.status().ok());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  const caors::meta::type type = test_registry.find_type<reflected_meta_state>();
  REQUIRE(type);
  CHECK(type.capability<caors::meta::cap::enumeration>());
  REQUIRE(type.metadata().find<category>());
  CHECK(type.metadata().find<category>()->text == "state");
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
}

TEST_CASE("meta enum - builder rejects duplicate value names", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  auto builder =
      test_registry_builder.type<duplicate_meta_state>("caors.test.meta.duplicate_state");
  builder.value("same", duplicate_meta_state::first);
  REQUIRE(builder.status().ok());

  builder.value("same", duplicate_meta_state::second);
  CHECK(builder.status() == caors::error{caors::meta::registration_errc::duplicate_name});
  CHECK(builder.commit() == caors::error{caors::meta::registration_errc::duplicate_name});
  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<duplicate_meta_state>());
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

TEST_CASE("声明与扩展按使用方定义的类型登记编辑器范围", "[meta][registry]") {
  using namespace caors;
  struct editor_range {
    int min;
    int max;
  };
  meta::registry_builder builder;
  auto entry = builder.type<annotated_sample>(
      caors::stable_type_id::literal("ab9a662d-b7cf-4b58-8114-c703d413bd04"));
  entry.property<&annotated_sample::field>("field")(editor_range{1, 4});
  REQUIRE(entry.property<&annotated_sample::other>("other").commit().ok());
  REQUIRE(builder.extend<annotated_sample>().property("other", editor_range{2, 8}).commit().ok());

  const auto registry = builder.build().value();
  const auto type = registry.resolve<annotated_sample>();
  const auto* field = type.find_property("field").metadata().find<editor_range>();
  const auto* other = type.find_property("other").metadata().find<editor_range>();
  REQUIRE(field);
  REQUIRE(other);
  CHECK(field->min == 1);
  CHECK(field->max == 4);
  CHECK(other->min == 2);
  CHECK(other->max == 8);
}

TEST_CASE("类型和属性分别拥有原生注解，同一目标重复登记拒绝整个类型", "[meta][registry]") {
  using namespace caors;
  constexpr auto id = guid::literal("4aebb860-d359-4893-a475-4108ab500625");
  meta::registry_builder builder;
  auto entry = builder.type<annotated_sample>(caors::stable_type_id{id});
  entry.metadata(label{1}).emplace_metadata<immovable_label>(3);
  SECTION("冻结后按归一化类型读取所属目标") {
    auto first = entry.property<&annotated_sample::field>("field");
    auto second = first.property<&annotated_sample::other>("other");
    second(label{4});
    REQUIRE(first(label{2}).commit().ok());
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
      bool reject_copy{};
      explicit throwing_annotation(bool reject) : reject_copy(reject) {}
      throwing_annotation(const throwing_annotation& other) : reject_copy(other.reject_copy) {
        if (reject_copy)
          throw copy_error{};
      }
    } annotation{true};
    auto property = entry.property<&annotated_sample::field>("field");
    REQUIRE_THROWS_AS(property(label{2}, annotation), copy_error);
    CHECK(entry.commit() == meta::registration_errc::invalid_argument);
    const auto published = builder.build();
    REQUIRE(published);
    CHECK_FALSE(published->resolve(caors::type_id_of<annotated_sample>()));
    return;
  }
#endif
  SECTION("代理保留声明的首个错误") {
    auto invalid = entry.property<&annotated_sample::field>("");
    invalid(label{2}).property<&annotated_sample::other>("other")(label{3});
    CHECK(entry.commit() == meta::registration_errc::invalid_field);
    const auto published = builder.build();
    REQUIRE(published);
    CHECK_FALSE(published->resolve(caors::type_id_of<annotated_sample>()));
    return;
  }
  SECTION("重复属性注解") { entry.property<&annotated_sample::field>("field", label{2}, label{3}); }
  CHECK(entry.commit() == meta::registration_errc::duplicate_component);
  auto registry = builder.build().value();
  CHECK_FALSE(registry.resolve(caors::type_id_of<annotated_sample>()));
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
  auto entry = builder.type<receiver>();
  const int* owned_number = nullptr;
  {
    meta::registry_builder source;
    REQUIRE(source.type<payload>().commit().ok());
    const auto registry = source.build().value();
    auto owned = meta::make_any(registry.resolve<payload>());
    REQUIRE(owned.try_cast<const payload>());
    owned_number = owned.try_cast<const payload>()->number.get();
    entry.method<&receiver::read>("read")(meta::registration::parameter_name("fallback"),
                                          meta::registration::default_argument(std::move(owned)));
  }
  REQUIRE(entry.commit().ok());
  REQUIRE(builder.type<payload>().commit().ok());
  const auto registry = builder.build().value();
  const auto type = registry.resolve<receiver>();
  receiver object;
  const auto host = meta::make_any_ref(type, object);
  const auto methods = type.find_overloads("read");
  const meta::argument_match_options options{.allow_default_arguments = true,
                                             .allow_named_arguments = true};
  const payload* frozen_default = nullptr;
  auto check = [&](auto args) {
    REQUIRE(methods.resolve(args, options));
    auto result = methods.invoke(host, args, options);
    REQUIRE(result.has_reference());
    CHECK_FALSE(result.ref());
    CHECK(result.const_ref().get_type().same_context_type(registry.resolve<payload>()));
    const auto* borrowed = result.template try_cast<const payload>();
    REQUIRE(borrowed);
    CHECK(borrowed->number.get() == owned_number);
    if (frozen_default)
      CHECK(borrowed == frozen_default);
    frozen_default = borrowed;
    CHECK(*borrowed->number == 73);
  };
  check(std::span<const meta::argument>{});
  check(std::span<const meta::named_argument>{});
#if CAORS_HAS_EXCEPTIONS
  auto exhausted = options;
  exhausted.scratch_resource = std::pmr::null_memory_resource();
  const auto read = methods.single();
  REQUIRE_THROWS_AS(read.matches_arguments(std::span<const meta::argument>{}, exhausted),
                    std::bad_alloc);
  REQUIRE_THROWS_AS(read.matches_arguments(std::span<const meta::named_argument>{}, exhausted),
                    std::bad_alloc);
  REQUIRE(read.matches_arguments(std::span<const meta::argument>{}, options));
#endif
}

TEST_CASE("方法代理按声明定位重载，追加声明后仍可写入各自的注解", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto entry = builder.type<method_sample>(
      caors::stable_type_id::literal("10d67711-1133-466f-86eb-89fa60238535"));
  auto reset = entry.property<&method_sample::n>("n").method<&method_sample::reset>("reset");
  auto read = reset.method<read_update>("update");
  auto add = read.method<add_update>("update");

  SECTION("同名重载分别保留注解、参数选项和调用行为") {
    reset(label{3});
    add(meta::registration::parameter_name("delta"), meta::registration::default_argument(4),
        label{2});
    REQUIRE(read(label{1}).commit().ok());
    auto registry = builder.build().value();
    auto type = registry.resolve<method_sample>();
    const auto methods = type.find_overloads("update");
    REQUIRE(methods.overloads().size() == 2);
    const auto getter = methods.overloads().at(0);
    const auto setter = methods.overloads().at(1);
    const auto reset_method = type.find_overloads("reset").single();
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
    REQUIRE(updated.try_cast<const int>());
    CHECK(*updated.try_cast<const int>() == 5);
    const auto current = getter.invoke(host);
    REQUIRE(current.try_cast<const int>());
    CHECK(*current.try_cast<const int>() == 5);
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
  const auto published = builder.build();
  REQUIRE(published);
  CHECK_FALSE(published->resolve(caors::type_id_of<method_sample>()));
}
