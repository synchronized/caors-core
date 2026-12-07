// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/declared/type_name.h"
#include "caors/identity/declared/type_guid.h"
#include "caors/meta.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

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

namespace caors::identity {

template <> struct type_name_traits<tests::meta_context::context_identity_type> {
  static constexpr std::string_view value = "caors.test.meta.context.identity";
};

template <> struct type_guid_traits<tests::meta_context::context_identity_type> {
  static constexpr identity::guid value = tests::meta_context::context_identity_guid;
};

} // namespace caors::identity

using namespace caors::tests::meta_context;

TEST_CASE("扩展可先于声明提交，缺失属性可补声明后重试", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder builder;
  auto ext = builder.extend<extension_host>();
  ext.emplace_metadata<fixed_note>(7).emplace_property_metadata<fixed_note>("health", 9);
  auto moved = std::move(builder);
  REQUIRE_FALSE(ext.commit());
  CHECK(ext.commit() == meta::registration_errc::invalid_argument);
  auto failure = moved.build();
  REQUIRE_FALSE(failure);
  CHECK(failure.error().cause == meta::registration_errc::invalid_field);
  CHECK(failure.error().target == type_id_of<extension_host>());
  CHECK(failure.error().property == "health");
  CHECK(failure.error().annotation == type_id_of<fixed_note>());
  REQUIRE_FALSE(moved.type<extension_host>(guid::nil(), "game.host")
                    .property<&extension_host::health>("health")
                    .commit());
  REQUIRE_FALSE(moved.extend<extension_host>().metadata(context_capability{11}).commit());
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

TEST_CASE("扩展只修改本地声明，重复键报告冲突位置", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder b;
  REQUIRE_FALSE(b.type<extension_host>(guid::nil())
                    .property<&extension_host::health>("health")(context_capability{1})
                    .commit());
  SECTION("正式声明与扩展的属性注解冲突") {
    REQUIRE_FALSE(b.extend<extension_host>().property("health", context_capability{2}).commit());
    auto r = b.build();
    REQUIRE_FALSE(r);
    CHECK(r.error().cause == meta::registration_errc::duplicate_component);
    CHECK(r.error().property == "health");
    CHECK(r.error().annotation == type_id_of<context_capability>());
    CHECK(r.error().extension == 0);
    CHECK_FALSE(r.error().previous_extension);
  }
  SECTION("不允许修改继承属性") {
    REQUIRE_FALSE(b.type<extension_child>(guid::nil()).base<extension_host>().commit());
    REQUIRE_FALSE(b.extend<extension_child>().property("health", context_capability{2}).commit());
    auto r = b.build();
    REQUIRE_FALSE(r);
    CHECK(r.error().cause == meta::registration_errc::invalid_field);
    CHECK(r.error().target == type_id_of<extension_child>());
  }
  SECTION("扩展可单独为原生类型创建记录，丢弃的候选不影响本代") {
    auto rejected = b.extend<int>();
    CHECK(rejected.metadata(context_capability{1}).metadata(context_capability{2}).commit() ==
          meta::registration_errc::duplicate_component);
    REQUIRE_FALSE(
        b.extend<int>().capability<meta::cap::scalar>().metadata(context_capability{3}).commit());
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
  REQUIRE_FALSE(builder.type<context_identity_type>(context_identity_guid).commit());
  REQUIRE_FALSE(builder.type<context_local_type>(caors::guid::nil()).commit());
  auto generation = builder.build();
  REQUIRE(generation);
  const auto target = generation->resolve<context_identity_type>();
  REQUIRE(generation->resolve(target.id()));
  CHECK(generation->resolve(target.id()).same_context_type(target));
  CHECK(generation->resolve(context_identity_guid).same_context_type(target));
  CHECK(generation->resolve(target.name()).same_context_type(target));
  CHECK(generation->resolve(target.name().view()).same_context_type(target));
  CHECK_FALSE(generation->resolve("caors.test.meta.context.unknown"));
  CHECK_FALSE(caors::string_name::find("caors.test.meta.context.unknown"));
  CHECK_FALSE(generation->resolve(caors::guid::nil()));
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
  caors::meta::registry test_registry;
  caors::meta::registry registry;

  const caors::meta::type static_type = caors::meta::resolve<context_local_type>(registry);
  REQUIRE(static_type);
  CHECK_FALSE(registry.find_type(static_type.id()));

  REQUIRE(caors::registration::type_<context_local_type>(registry, "caors.test.meta.context.local")
              .commit() == caors::error{});

  const caors::meta::type local = caors::meta::find<context_local_type>(registry);
  REQUIRE(local);
  CHECK(local.valid());
  CHECK(local.name() == "caors.test.meta.context.local");
  CHECK(caors::meta::find(registry, "caors.test.meta.context.local").id() == local.id());

  CHECK_FALSE(caors::meta::find<context_local_type>(test_registry));
  CHECK_FALSE(caors::meta::find(test_registry, "caors.test.meta.context.local"));
}

TEST_CASE("meta registry - typed find does not mutate local registry", "[meta]") {
  caors::meta::registry registry;

  CHECK(registry.size() == 0);
  CHECK_FALSE(caors::meta::find<context_find_only_type>(registry));
  CHECK(registry.size() == 0);

  const caors::meta::type static_type = caors::meta::resolve<context_find_only_type>(registry);
  REQUIRE(static_type);
  CHECK_FALSE(registry.find_type(static_type.id()));
  CHECK(registry.size() == 0);
}

TEST_CASE("meta registry - 类型化元数据只在所属注册表可见", "[meta]") {
  caors::meta::registry test_registry;
  caors::meta::registry registry;

  const context_capability capability{42};
  REQUIRE(caors::registration::type_<context_capability_type>(registry,
                                                              "caors.test.meta.context.capability")
              .metadata(capability)
              .commit() == caors::error{});

  const caors::meta::type local = caors::meta::find<context_capability_type>(registry);
  REQUIRE(local);
  const context_capability* found = local.metadata().find<context_capability>();
  REQUIRE(found != nullptr);
  CHECK(found->value == 42);

  CHECK_FALSE(caors::meta::find<context_capability_type>(test_registry));
  CHECK(caors::meta::resolve<context_capability_type>().metadata().find<context_capability>() ==
        nullptr);
}

TEST_CASE("meta registry - static identity is shared by independent registries", "[meta]") {
  caors::meta::registry first_registry;
  caors::meta::registry second_registry;

  REQUIRE(caors::registration::type_<context_identity_type>(first_registry,
                                                            "caors.test.meta.context.identity")
              .commit() == caors::error{});
  REQUIRE(caors::registration::type_<context_identity_type>(second_registry,
                                                            "caors.test.meta.context.identity")
              .commit() == caors::error{});

  const caors::meta::type first_type = caors::meta::find<context_identity_type>(first_registry);
  const caors::meta::type second_type = caors::meta::find<context_identity_type>(second_registry);
  REQUIRE(first_type);
  REQUIRE(second_type);
  CHECK(first_type.id() == second_type.id());
  CHECK(first_type.name() == second_type.name());
  CHECK(first_type.guid() == context_identity_guid);
  CHECK(second_type.guid() == context_identity_guid);
  CHECK(first_registry.size() == 1);
  CHECK(second_registry.size() == 1);
}
