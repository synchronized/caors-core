// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/detail/type/access.h"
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

#include <type_traits>
#include <typeinfo>

namespace {

template <typename Key>
concept registry_lookup_key =
    requires(const caors::meta::registry& registry, const Key& key) { registry.find_type(key); };

static_assert(registry_lookup_key<caors::type_id>);
static_assert(!registry_lookup_key<std::type_info>);

struct registration_actor final {
  int value = 0;

  int get_value() const { return value; }
  void set_value(int next) { value = next; }
};

template <typename Draft>
concept runtime_property =
    requires(Draft& draft, int registration_actor::* member) { draft.property("value", member); };

template <typename Draft>
concept runtime_method = requires(Draft& draft, void (registration_actor::*method)(int)) {
  draft.method("set_value", method);
};

template <typename Draft>
concept runtime_readonly =
    requires(Draft& draft) { draft.property_readonly("value", &registration_actor::get_value); };

template <typename Draft>
concept runtime_accessors = requires(Draft& draft) {
  draft.property("value", &registration_actor::get_value, &registration_actor::set_value);
};

using actor_draft = caors::meta::registry_builder::type_registration<registration_actor>;
static_assert(!runtime_property<actor_draft>);
static_assert(!runtime_method<actor_draft>);
static_assert(!runtime_readonly<actor_draft>);
static_assert(!runtime_accessors<actor_draft>);

constexpr int (registration_actor::*null_getter)() const = nullptr;
constexpr void (registration_actor::*null_setter)(int) = nullptr;
constexpr int registration_actor::* null_field = nullptr;
constexpr registration_actor (*null_factory)() = nullptr;
constexpr int (*null_reader)(const registration_actor&) = nullptr;
constexpr void (*null_writer)(registration_actor&, int) = nullptr;

template <typename D, auto Get, auto Set = nullptr>
concept can_bind = requires(D& draft) { draft.template property<Get, Set>("test"); };
template <typename D, auto Get, auto Set>
concept can_annotate = requires(D& draft) { draft.template property<Get, Set>("test", 1, true); };
template <typename D>
concept null_method_allowed = requires(D& draft) { draft.template method<null_getter>("bad", 1); };
template <typename D>
concept null_factory_allowed = requires(D& draft) { draft.template factory<null_factory>(1); };

template <typename D> consteval bool checks_bindings() {
  constexpr auto get = &registration_actor::get_value;
  constexpr auto set = &registration_actor::set_value;
  static_assert(can_bind<D, get> && can_bind<D, nullptr, set> && can_annotate<D, get, set>);
  static_assert(!can_bind<D, nullptr> && !can_bind<D, null_field>);
  static_assert(!can_bind<D, null_getter, set> && !can_bind<D, get, null_setter>);
  static_assert(!can_annotate<D, null_reader, set> && !can_annotate<D, get, null_writer>);
  static_assert(!null_method_allowed<D> && !null_factory_allowed<D>);
  return true;
}

static_assert(checks_bindings<actor_draft>());
static_assert(checks_bindings<actor_draft::property_proxy>());

registration_actor make_actor(int value) { return {value}; }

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

TEST_CASE("登记代理转发多条注解且保留声明归属", "[registration]") {
  namespace meta = caors::meta;
  meta::registry_builder builder;
  auto draft = builder.type<registration_actor>("test.annotations");
  auto field = draft.property<&registration_actor::value>("value");
  field.method<&registration_actor::get_value>("get", 1, true);
  field.constructor<>(2, true);
  field.factory<&make_actor>(3, true);
  field(4, true);
  REQUIRE(draft.commit().ok());

  enum class mode { idle, running };
  auto states = builder.type<mode>("test.mode");
  states.value("idle", mode::idle).value("running", mode::running, 5, true);
  REQUIRE(states.commit().ok());
  auto owner = builder.build().value();
  auto type = owner.resolve<registration_actor>();
  auto check = [](const meta::metadata_set& data, int expected) {
    REQUIRE(data.find<int>());
    CHECK(*data.find<int>() == expected);
    REQUIRE(data.find<bool>());
    CHECK(*data.find<bool>());
  };
  check(type.find_overloads("get").single().metadata(), 1);
  REQUIRE(type.constructions().size() == 2);
  check(type.constructions().front().metadata(), 2);
  check(type.constructions().back().metadata(), 3);
  check(type.find_property("value").metadata(), 4);
  auto values = owner.resolve<mode>().capability<meta::cap::enumeration>();
  REQUIRE(values.find("running"));
  check(values.find("running")->metadata(), 5);
  REQUIRE(values.find("idle"));
  CHECK_FALSE(values.find("idle")->metadata().find<int>());
}

TEST_CASE("交错的多个重载组按登记顺序归位且保留注解", "[registration]") {
  caors::meta::registry_builder builder;
  auto draft = builder.type<registration_actor>("test.cycles");
  // 原顺序 a0 b0 c0 d0 a1 b1 c1 d1，整理时包含两个长度为三的置换环。
  for (const auto name : {"a", "b", "c", "d"})
    draft.method<&registration_actor::get_value>(name, static_cast<int>(name[0]));
  for (const auto name : {"a", "b", "c", "d"})
    draft.method<&registration_actor::set_value>(name, static_cast<int>(name[0]) + 1);
  REQUIRE(draft.commit().ok());
  auto registry = builder.build().value();
  const auto groups = registry.resolve<registration_actor>().methods();
  REQUIRE(groups.size() == 4);
  for (std::size_t i = 0; i < groups.size(); ++i) {
    const auto group = groups.at(i);
    REQUIRE(group.name().view().size() == 1);
    CHECK(group.name().view().front() == static_cast<char>('a' + i));
    REQUIRE(group.overloads().size() == 2);
    for (std::size_t j = 0; j < 2; ++j) {
      const auto method = group.overloads().at(j);
      CHECK(method.name() == group.name());
      CHECK(method.parameter_count() == j);
      const auto* label = method.metadata().find<int>();
      REQUIRE(label);
      CHECK(*label == 'a' + static_cast<int>(i + j));
    }
  }
}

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
          .property<&registration_actor::value>("value")(caors::serialization::field{})
          .method<&registration_actor::set_value>("set_value")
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
  CHECK(static_cast<bool>(meta_type.find_overloads("set_value")));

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
              .property<&duplicate_actor::first>("first")(caors::serialization::field{})
              .metadata(caors::serialization::record{})
              .commit() == caors::error{});

  const caors::error duplicate_status =
      test_registry_builder.type<duplicate_actor>("caors.test.registration.duplicate")
          .property<&duplicate_actor::second>("second")(caors::serialization::field{})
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
  builder.property<&registration_validate_type::value>("value")(caors::serialization::field{})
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
      .property<&duplicate_field_annotation_actor::value>("value")(caors::serialization::field{},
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
  builder.property<&registration_frozen_validate_type::value>("value");

  const caors::error status = builder.validate();
  REQUIRE(status.failed());
  CHECK(status.code().category() == caors::meta::error_category());
  CHECK(status == caors::meta::registration_errc::invalid_argument);
  CHECK_FALSE(registry.find_type<registration_frozen_validate_type>());
}

#if CAORS_HAS_EXCEPTIONS
namespace {
using namespace caors;
using meta::detail::type_access;
using meta::detail::type_record;
using meta::detail::type_record_ptr;

static_assert(std::is_trivially_destructible_v<type_record>);
static_assert(std::is_trivially_destructible_v<meta::detail::type_descriptor>);
static_assert(!std::is_move_constructible_v<type_record>);
static_assert(!std::is_copy_constructible_v<type_record>);
static_assert(std::is_nothrow_move_constructible_v<type_record_ptr>);
static_assert(std::is_nothrow_move_assignable_v<type_record_ptr>);
static_assert(sizeof(meta::type) == 2 * sizeof(void*));

TEST_CASE("草稿创建失败、丢弃和构建器失效都归还原资源", "[registration][record]") {
  tests::failing_resource resource;
  {
    meta::registry_builder builder{{&resource}};
    const auto baseline = resource.bytes_in_use;
    const auto before = resource.allocations;
    CHECK(builder.type<int>("").validate().failed());
    CHECK(resource.allocations == before);
    resource.fail_at = before + 1;
    REQUIRE_THROWS_AS(builder.type<int>(), std::bad_alloc);
    CHECK(resource.bytes_in_use == baseline);
    {
      auto draft = builder.type<int>();
      REQUIRE(draft.validate().ok());
      CHECK(resource.bytes_in_use == baseline + sizeof(type_record));
    }
    CHECK(resource.bytes_in_use == baseline);
    {
      auto draft = builder.type<int>();
      resource.fail_at = resource.allocations + 1;
      REQUIRE_THROWS_AS(draft.metadata(3), std::bad_alloc);
      draft.metadata(4);
      REQUIRE(draft.validate().ok());
      CHECK(resource.bytes_in_use > baseline + sizeof(type_record));
    }
    CHECK(resource.bytes_in_use == baseline);
  }
  CHECK(resource.bytes_in_use == 0);
  {
    auto expired = [&] {
      meta::registry_builder builder{{&resource}};
      auto draft = builder.type<int>();
      draft.metadata(7);
      return draft;
    }();
    CHECK(expired.validate().failed());
    CHECK(expired.commit().failed());
  }
  CHECK(resource.bytes_in_use == 0);
}

TEST_CASE("移动或提交后的代理不能更改已经移交的记录", "[registration][record]") {
  meta::registry_builder builder;
  auto source = builder.type<registration_actor>();
  auto old = source.property<&registration_actor::value>("value");
  auto target = std::move(source);
  old(7);
  CHECK(source.validate().failed());
  CHECK(source.commit().failed());
  auto proxy = target.method<&registration_actor::set_value>("set");
  REQUIRE(target.commit().ok());
  proxy(9);
  CHECK(target.commit().failed());
  const auto owner = builder.build().value();
  const auto type = owner.resolve<registration_actor>();
  REQUIRE(type.find_property("value"));
  CHECK_FALSE(type.find_property("value").metadata().find<int>());
}

TEST_CASE("交错重载整理失败可继续编辑并通过原代理添加注解", "[registration][record]") {
  std::size_t count = 0;
  for (std::size_t attempt = 0; attempt <= count; ++attempt) {
    tests::failing_resource resource;
    {
      meta::registry_builder builder{{&resource}};
      auto draft = builder.type<registration_actor>("test.interleaved");
      auto get = draft.method<&registration_actor::get_value>("a");
      auto set = draft.method<&registration_actor::set_value>("b");
      auto later = draft.method<&registration_actor::set_value>("a");
      draft.method<&registration_actor::get_value>("b");
      draft.method<&registration_actor::get_value>("c");
      draft.method<&registration_actor::get_value>("d");
      const auto before = resource.allocations;
      if (attempt) {
        resource.fail_at = before + attempt;
        REQUIRE_THROWS_AS(draft.commit(), std::bad_alloc);
        REQUIRE(draft.validate().ok());
        draft.method<&registration_actor::get_value>("extra");
        later(2);
        get(1);
        set(3);
      }
      REQUIRE(draft.commit().ok());
      if (!attempt)
        count = resource.allocations - before;
      auto owner = builder.build().value();
      auto type = owner.resolve<registration_actor>();
      auto a = type.find_overloads("a");
      auto b = type.find_overloads("b");
      REQUIRE(a.overloads().size() == 2);
      REQUIRE(b.overloads().size() == 2);
      CHECK(type.find_method("c"));
      CHECK(type.find_method("d"));
      CHECK_FALSE(a.single());
      CHECK_FALSE(type.find_overloads("missing").single());
      CHECK(a.overloads().at(0).parameter_count() == 0);
      CHECK(a.overloads().at(1).parameter_count() == 1);
      CHECK(b.overloads().at(0).parameter_count() == 1);
      CHECK(b.overloads().at(1).parameter_count() == 0);
      if (attempt) {
        CHECK(type.find_overloads("extra").single());
        auto check = [](meta::method method, int expected) {
          REQUIRE(method.metadata().find<int>());
          CHECK(*method.metadata().find<int>() == expected);
        };
        check(a.overloads().at(0), 1);
        check(a.overloads().at(1), 2);
        check(b.overloads().at(0), 3);
      }
    }
    CHECK(resource.bytes_in_use == 0);
  }
  CHECK(count > 0);
}

TEST_CASE("索引分配失败保留草稿地址、编辑能力和已有声明", "[registration][record]") {
  constexpr stable_type_id id{guid::literal("370adbad-d465-4b21-b676-3be2568837e0")};
  constexpr auto name = "test.schema.atomic";
  std::size_t count = 0;
  for (std::size_t attempt = 0; attempt <= count; ++attempt) {
    tests::failing_resource resource;
    {
      meta::registry_builder builder{{&resource}};
      auto draft = builder.type<registration_validate_type>(id, name);
      const auto* address = resource.last_allocation;
      draft.property<&registration_validate_type::value>("value")(serialization::field{})
          .metadata(serialization::record{});
      const auto before = resource.allocations;
      if (attempt) {
        resource.fail_at = before + attempt;
        REQUIRE_THROWS_AS(draft.commit(), std::bad_alloc);
        REQUIRE(draft.validate().ok());
        draft.metadata(42);
      }
      REQUIRE(draft.commit().ok());
      if (!attempt) {
        count = resource.allocations - before;
        REQUIRE(count >= 3);
      }
      CHECK(draft.validate().failed());
      CHECK(draft.commit().failed());
      CHECK(builder.type<registration_actor>(id, "conflict").commit() ==
            meta::registration_errc::duplicate_guid);
      CHECK(builder.type<duplicate_field_annotation_actor>(name).commit() ==
            meta::registration_errc::duplicate_name);
      CHECK(builder.type<registration_validate_type>(name).commit() ==
            meta::registration_errc::duplicate_id);
      // 扩表不能改变已提交节点的地址。
      auto append = [&]<typename... T>() { return (builder.type<T>().commit().ok() && ...); };
      REQUIRE((append.operator()<int, long, short, float, double, unsigned, bool, char>()));
      const auto owner = builder.build().value();
      const auto value = owner.resolve(id);
      REQUIRE(type_access::registered_record_of(value) == address);
      CHECK(type_access::registered_record_of(owner.resolve(name)) == address);
      CHECK(type_access::registered_record_of(owner.resolve<registration_validate_type>()) ==
            address);
      CHECK(type_access::registered_record_of(
                owner.resolve(type_id_of<registration_validate_type>())) == address);
      REQUIRE(value.metadata().find<serialization::record>());
      REQUIRE(value.find_property("value").metadata().find<serialization::field>());
      if (attempt) {
        REQUIRE(value.metadata().find<int>());
        CHECK(*value.metadata().find<int>() == 42);
      }
    }
    CHECK(resource.bytes_in_use == 0);
  }
}
TEST_CASE("隐式登记无法提交时释放详情并恢复先前扩展", "[registration][record]") {
  tests::failing_resource resource;
  {
    meta::registry_builder builder{{&resource}};
    REQUIRE(builder.extend<registration_actor>().metadata(17).commit().ok());
    REQUIRE(builder.extend<registration_actor>().property("value", 23).commit().ok());
    REQUIRE_FALSE(builder.build());
    auto draft = builder.type<registration_actor>();
    draft.property<&registration_actor::value>("value");
    REQUIRE(draft.commit().ok());
    const auto generation = builder.build().value();
    const auto type = generation.resolve<registration_actor>();
    REQUIRE(type.metadata().find<int>());
    CHECK(*type.metadata().find<int>() == 17);
    const auto property = type.find_property("value");
    REQUIRE(property.metadata().find<int>());
    CHECK(*property.metadata().find<int>() == 23);
  }
  CHECK(resource.bytes_in_use == 0);
}
} // namespace
#endif
