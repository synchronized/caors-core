// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/stable_type_id.h"
#include "caors/identity/type_declaration.h"
#include "caors/meta.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>
#include <utility>
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

namespace {
template <typename R> concept borrows_native = requires(R&& r) {
  std::forward<R>(r).template resolve<int>();
};
template <typename R, typename K> concept borrows_key = requires(R&& r, K key) {
  std::forward<R>(r).resolve(key);
};
template <typename R> concept borrows_module = requires(R&& r) {
  std::forward<R>(r).find_module("module");
};
template <typename R> concept borrows_types = requires(R&& r) {
  std::forward<R>(r).types();
};
template <typename R>
concept readonly_metadata = requires(R& record) {
  { record.metadata() } -> std::same_as<const caors::meta::metadata_set&>;
};
static_assert(readonly_metadata<caors::meta::detail::type_record>);
static_assert(readonly_metadata<caors::meta::detail::property_record>);
static_assert(readonly_metadata<caors::meta::detail::method_record>);
static_assert(readonly_metadata<caors::meta::detail::construction_record>);

using generation_ref = caors::meta::registry_ref;
static_assert(borrows_native<const generation_ref&> && borrows_module<const generation_ref&> &&
              borrows_types<const generation_ref&>);
static_assert(!borrows_native<generation_ref> && !borrows_module<generation_ref> &&
              !borrows_types<generation_ref>);
static_assert(!borrows_key<generation_ref, caors::meta::type> &&
              !borrows_key<generation_ref, caors::type_id> &&
              !borrows_key<generation_ref, caors::stable_type_id> &&
              !borrows_key<generation_ref, caors::string_name> &&
              !borrows_key<generation_ref, std::string_view>);
} // namespace

namespace caors::tests::meta_context {

struct context_local_type {};
struct context_find_only_type {};
struct context_capability_type {};
struct context_identity_type {};
struct extension_host {
  int health{};
};
struct extension_child : extension_host {};
struct fixed_note {
  explicit fixed_note(int n) : value(n) {}
  fixed_note(const fixed_note&) = delete;
  int value;
};

inline constexpr auto context_identity_guid =
    guid::from_bytes({0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87, 0x98, 0xA9, 0xBA, 0xCB, 0xDC, 0xED,
                      0xFE, 0x0F, 0x10});

struct context_capability {
  int value = 0;
};

} // namespace caors::tests::meta_context

namespace caors {

template <> struct type_declaration_traits<tests::meta_context::context_identity_type> {
  static constexpr type_declaration value{
      .stable_id = caors::stable_type_id{tests::meta_context::context_identity_guid},
      .name = "caors.test.meta.context.identity"};
};

} // namespace caors

using namespace caors::tests::meta_context;

TEST_CASE("扩展可先于声明提交，缺失属性可补声明后重试", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto ext = builder.extend<extension_host>();
  ext.emplace_metadata<fixed_note>(7).emplace_property_metadata<fixed_note>("health", 9);
  auto moved = std::move(builder);
  REQUIRE(ext.commit().ok());
  CHECK(ext.commit() == meta::registration_errc::invalid_argument);
  auto failure = moved.build();
  REQUIRE_FALSE(failure);
  CHECK(failure.error().cause == meta::registration_errc::invalid_field);
  CHECK(failure.error().target == type_id_of<extension_host>());
  CHECK(failure.error().property == "health");
  CHECK(failure.error().annotation == type_id_of<fixed_note>());
  REQUIRE(moved.type<extension_host>("game.host")
              .property<&extension_host::health>("health")
              .commit()
              .ok());
  REQUIRE(moved.extend<extension_host>().metadata(context_capability{11}).commit().ok());
  auto unused = moved.extend<extension_host>();
  auto generation = moved.build().value();
  CHECK(unused.commit() == meta::registration_errc::invalid_argument);
  const auto type = generation.resolve<extension_host>();
  REQUIRE(type.metadata().find<fixed_note>());
  CHECK(type.metadata().find<fixed_note>()->value == 7);
  REQUIRE(type.metadata().find<context_capability>());
  CHECK(type.metadata().find<context_capability>()->value == 11);
  const auto health = type.find_property("health");
  REQUIRE(health.metadata().find<fixed_note>());
  CHECK(health.metadata().find<fixed_note>()->value == 9);
}

TEST_CASE("扩展冲突后逆序恢复注解和能力，重试仍定位原冲突", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  REQUIRE(builder.type<extension_host>().property<&extension_host::health>("health").commit().ok());
  REQUIRE(builder.extend<extension_host>()
              .emplace_metadata<fixed_note>(7)
              .emplace_property_metadata<fixed_note>("health", 9)
              .commit()
              .ok());
  REQUIRE(builder.extend<int>().capability<meta::cap::scalar>().commit().ok());
  SECTION("属性注解冲突") {
    REQUIRE(builder.extend<extension_host>()
                .emplace_property_metadata<fixed_note>("health", 10)
                .commit()
                .ok());
    for (int attempt = 0; attempt < 2; ++attempt) {
      auto result = builder.build();
      REQUIRE_FALSE(result);
      CHECK(result.error().cause == meta::registration_errc::duplicate_component);
      CHECK(result.error().property == "health");
      CHECK(result.error().annotation == type_id_of<fixed_note>());
      CHECK(result.error().extension == 2);
      CHECK(result.error().previous_extension == 0);
    }
  }
  SECTION("能力冲突") {
    REQUIRE(builder.extend<int>().capability<meta::cap::scalar>().commit().ok());
    for (int attempt = 0; attempt < 2; ++attempt) {
      auto result = builder.build();
      REQUIRE_FALSE(result);
      CHECK(result.error().cause == meta::registration_errc::duplicate_component);
      CHECK(result.error().capability == meta::cap::contract_id<meta::cap::scalar>());
      CHECK(result.error().extension == 2);
      CHECK(result.error().previous_extension == 1);
    }
  }
}

TEST_CASE("扩展只修改本地声明，重复键报告冲突位置", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder b;
  REQUIRE(b.type<extension_host>()
              .property<&extension_host::health>("health")(context_capability{1})
              .commit()
              .ok());
  SECTION("正式声明与扩展的属性注解冲突") {
    REQUIRE(b.extend<extension_host>().property("health", context_capability{2}).commit().ok());
    auto r = b.build();
    REQUIRE_FALSE(r);
    CHECK(r.error().cause == meta::registration_errc::duplicate_component);
    CHECK(r.error().property == "health");
    CHECK(r.error().annotation == type_id_of<context_capability>());
    CHECK(r.error().extension == 0);
    CHECK_FALSE(r.error().previous_extension);
  }
  SECTION("不允许修改继承属性") {
    REQUIRE(b.type<extension_child>().base<extension_host>().commit().ok());
    REQUIRE(b.extend<extension_child>().property("health", context_capability{2}).commit().ok());
    auto r = b.build();
    REQUIRE_FALSE(r);
    CHECK(r.error().cause == meta::registration_errc::invalid_field);
    CHECK(r.error().target == type_id_of<extension_child>());
  }
  SECTION("扩展可单独为原生类型创建记录，丢弃的候选不影响本代") {
    auto rejected = b.extend<int>();
    CHECK(rejected.metadata(context_capability{1}).metadata(context_capability{2}).commit() ==
          meta::registration_errc::duplicate_component);
    REQUIRE(b.extend<int>()
                .capability<meta::cap::scalar>()
                .metadata(context_capability{3})
                .commit()
                .ok());
    auto generation = b.build().value();
    auto integer = generation.resolve(type_id_of<int>());
    REQUIRE(integer.valid());
    REQUIRE(integer.metadata().find<context_capability>());
    CHECK(integer.metadata().find<context_capability>()->value == 3);
    CHECK_FALSE(meta::resolve<int>().metadata().find<context_capability>());
  }
}

TEST_CASE("冻结代按身份查询和枚举只返回本代登记的类型", "[meta]") {
  namespace meta = caors::meta;
  meta::registry_builder builder;
  REQUIRE(builder.type<context_identity_type>(caors::stable_type_id{context_identity_guid})
              .commit()
              .ok());
  REQUIRE(builder.type<context_local_type>().commit().ok());
  auto generation = builder.build();
  REQUIRE(generation);
  const auto target = generation->resolve<context_identity_type>();
  REQUIRE(generation->resolve(target.id()));
  CHECK(generation->resolve(target.id()).same_context_type(target));
  CHECK(
      generation->resolve(caors::stable_type_id{context_identity_guid}).same_context_type(target));
  CHECK(generation->resolve(target.name()).same_context_type(target));
  CHECK(generation->resolve(target.name().view()).same_context_type(target));
  CHECK_FALSE(generation->resolve("caors.test.meta.context.unknown"));
  CHECK_FALSE(caors::string_name::find("caors.test.meta.context.unknown"));
  CHECK_FALSE(generation->resolve(caors::stable_type_id::nil()));
  CHECK_FALSE(generation->resolve(caors::type_id_of<int>()));
  CHECK(generation->owns(generation->resolve<int>()));
  CHECK_FALSE(generation->owns(meta::resolve<int>()));
  const auto all = generation->types();
  REQUIRE(all.size() == 2);
  CHECK(all[0].id() != all[1].id());
  for (const auto& t : all) {
    CHECK(generation->owns(t));
    CHECK((t.id() == target.id() || t.id() == caors::type_id_of<context_local_type>()));
  }
  const meta::registry_ref empty;
  CHECK(empty.types().empty());
  CHECK_FALSE(empty.resolve(target.id()));
}

TEST_CASE("meta registry - local registry isolates registered type data", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  caors::meta::registry_builder registry_builder;

  const auto empty = caors::meta::registry_builder{}.build().value();
  const auto static_type = empty.resolve<context_local_type>();
  REQUIRE(static_type);
  CHECK_FALSE(empty.resolve(static_type.id()));

  REQUIRE(registry_builder.type<context_local_type>("caors.test.meta.context.local").commit() ==
          caors::error{});

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const caors::meta::type local = registry.find_type<context_local_type>();
  REQUIRE(local);
  CHECK(local.valid());
  CHECK(local.name() == "caors.test.meta.context.local");
  CHECK(registry.find_type("caors.test.meta.context.local").id() == local.id());

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<context_local_type>());
  CHECK_FALSE(test_registry.find_type("caors.test.meta.context.local"));
}

TEST_CASE("meta registry - typed find does not mutate local registry", "[meta]") {
  caors::meta::registry_builder registry_builder;

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  CHECK(registry.size() == 0);
  CHECK_FALSE(registry.find_type<context_find_only_type>());
  CHECK(registry.size() == 0);

  const caors::meta::type static_type = caors::meta::resolve<context_find_only_type>(registry);
  REQUIRE(static_type);
  CHECK_FALSE(registry.find_type(static_type.id()));
  CHECK(registry.size() == 0);
}

TEST_CASE("meta registry - 类型化元数据只在所属注册表可见", "[meta]") {
  caors::meta::registry_builder test_registry_builder;
  caors::meta::registry_builder registry_builder;

  const context_capability capability{42};
  REQUIRE(registry_builder.type<context_capability_type>("caors.test.meta.context.capability")
              .metadata(capability)
              .commit() == caors::error{});

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  const caors::meta::type local = registry.find_type<context_capability_type>();
  REQUIRE(local);
  const context_capability* found = local.metadata().find<context_capability>();
  REQUIRE(found != nullptr);
  CHECK(found->value == 42);

  const auto test_registry_owner = test_registry_builder.build().value();
  const auto& test_registry = *test_registry_owner;
  CHECK_FALSE(test_registry.find_type<context_capability_type>());
  CHECK(caors::meta::resolve<context_capability_type>().metadata().find<context_capability>() ==
        nullptr);
}

TEST_CASE("meta registry - static identity is shared by independent registries", "[meta]") {
  caors::meta::registry_builder first_registry_builder;
  caors::meta::registry_builder second_registry_builder;

  REQUIRE(first_registry_builder.type<context_identity_type>("caors.test.meta.context.identity")
              .commit() == caors::error{});
  REQUIRE(second_registry_builder.type<context_identity_type>("caors.test.meta.context.identity")
              .commit() == caors::error{});

  const auto first_registry_owner = first_registry_builder.build().value();
  const auto& first_registry = *first_registry_owner;
  const caors::meta::type first_type = first_registry.find_type<context_identity_type>();
  const auto second_registry_owner = second_registry_builder.build().value();
  const auto& second_registry = *second_registry_owner;
  const caors::meta::type second_type = second_registry.find_type<context_identity_type>();
  REQUIRE(first_type);
  REQUIRE(second_type);
  CHECK(first_type.id() == second_type.id());
  CHECK(first_type.name() == second_type.name());
  CHECK(first_type.stable_id().value() == context_identity_guid);
  CHECK(second_type.stable_id().value() == context_identity_guid);
  CHECK(first_registry.size() == 1);
  CHECK(second_registry.size() == 1);
}

namespace {
template <typename Key>
concept accepts_type_identity =
    requires(caors::meta::registry_builder& builder, caors::meta::registry_ref owner, Key key) {
      builder.type<context_identity_type>(key);
      builder.type<context_identity_type>(key, "player");
      owner.resolve(key);
    };
static_assert(accepts_type_identity<caors::stable_type_id>);
template <class Key>
concept accepts_any_identity_entry =
    requires(caors::meta::registry_builder& b, Key k) { b.type<context_identity_type>(k); } ||
    requires(caors::meta::registry_builder& b, Key k) {
      b.type<context_identity_type>(k, "player");
    } || requires(caors::meta::registry_ref r, Key k) { r.resolve(k); } ||
    requires(const caors::meta::registry& r, Key k) { r.find_type(k); };
template <class Builder>
concept accepts_untyped_empty =
    requires(Builder& b) { b.template type<context_identity_type>({}); };
static_assert(!accepts_any_identity_entry<caors::guid>);
static_assert(!accepts_untyped_empty<caors::meta::registry_builder>);
static_assert(!std::is_default_constructible_v<caors::meta::registry>);
static_assert(sizeof(caors::meta::type) == 2 * sizeof(void*));
static_assert(std::is_trivially_copyable_v<caors::meta::type>);
} // namespace

TEST_CASE("两指针视图跨代回退时只保留原生声明", "[meta][registry]") {
  using namespace caors;
  constexpr stable_type_id assigned{context_identity_guid};
  meta::registry_builder first;
  REQUIRE(first.type<context_local_type>(assigned, "host.local")
              .metadata(context_capability{6})
              .commit()
              .ok());
  const auto source = first.build().value();
  const auto original = source.resolve(assigned);
  REQUIRE(original);
  REQUIRE(original.metadata().find<context_capability>());

  const auto empty = meta::registry_builder{}.build().value();
  const auto fallback = empty.resolve(original);
  REQUIRE(fallback);
  CHECK(empty.owns(fallback));
  CHECK_FALSE(source.owns(fallback));
  CHECK_FALSE(fallback.stable_id());
  CHECK_FALSE(fallback.metadata().find<context_capability>());
  CHECK_FALSE(empty.resolve(assigned));
  CHECK_FALSE(empty.resolve(original.id()));
  CHECK(empty.types().empty());
  CHECK(fallback.same_context_type(empty.resolve<context_local_type>()));
  CHECK_FALSE(fallback.same_context_type(meta::resolve<context_local_type>()));

  meta::registry_builder second;
  REQUIRE(second.type<context_identity_type>().commit().ok());
  const auto target = second.build().value();
  CHECK(target.resolve(assigned).id() == type_id_of<context_identity_type>());
  CHECK_FALSE(target.resolve(original).stable_id());
  CHECK(original.stable_id() == assigned);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("未写入详情的登记记录只读查询不分配注册代内存", "[meta][registry][native_record]") {
  using namespace caors;
  using record = meta::detail::type_record;
  static_assert(std::same_as<decltype(std::declval<record&>().find_property(string_name{})),
                             const meta::detail::property_record*>);
  tests::failing_resource resource;
  meta::registry_builder builder{meta::registry_options{&resource}};
  REQUIRE(builder.type<context_local_type>("record.empty").commit().ok());
  const auto owner = builder.build().value();
  const auto* local =
      meta::detail::type_access::registered_record_of(owner.resolve<context_local_type>());
  REQUIRE(local);
  const string_name missing{"missing"};
  const auto before = resource.allocations;
  CHECK_FALSE(local->metadata().find<int>());
  CHECK_FALSE(local->find_property(missing));
  CHECK_FALSE(local->find_nested_type(missing));
  CHECK(local->properties().empty());
  CHECK(resource.allocations == before);
}
#endif

TEST_CASE("静态默认记录与登记记录使用同一类型且互不覆盖", "[meta][registry][native_record]") {
  using namespace caors;
  using meta::detail::type_access;
  const auto native = meta::resolve<context_local_type>();
  const auto* descriptor = type_access::native_of(native);
  REQUIRE(descriptor != nullptr);
  const meta::detail::type_record& record = descriptor->native_record;
  CHECK(record.descriptor == descriptor);
  CHECK(record.id == native.id());
  CHECK(record.stable_id == native.stable_id());
  CHECK_FALSE(record.resource());
  CHECK_FALSE(type_access::registered_record_of(native));
  CHECK_FALSE(type_access::registered_record_of(type_access::make(nullptr, &record)));

  meta::registry_builder builder;
  constexpr stable_type_id assigned{context_identity_guid};
  REQUIRE(builder.type<context_local_type>(assigned, "record.local").commit().ok());
  const auto owner = builder.build().value();
  const auto registered = owner.resolve<context_local_type>();
  const auto* local = type_access::registered_record_of(registered);
  REQUIRE(local != nullptr);
  CHECK(local != &record);
  CHECK(local->descriptor == descriptor);
  CHECK(local->stable_id == assigned);
  CHECK(registered.name().view() == "record.local");

  const auto empty = meta::registry_builder{}.build().value();
  const auto fallback = empty.resolve(registered);
  CHECK(type_access::native_of(fallback) == descriptor);
  CHECK_FALSE(type_access::registered_record_of(fallback));
  CHECK(fallback.name() == native.name());
  CHECK(fallback.stable_id() == record.stable_id);
  CHECK(empty.types().empty());
}
