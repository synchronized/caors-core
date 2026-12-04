// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

namespace caors::tests::meta_context {

struct context_local_type {};
struct context_find_only_type {};
struct context_capability_type {};
struct context_identity_type {};

inline constexpr auto context_identity_guid =
    guid::from_bytes({0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87, 0x98, 0xA9, 0xBA, 0xCB, 0xDC, 0xED,
                      0xFE, 0x0F, 0x10});

struct context_capability {
  int value = 0;
};

} // namespace caors::tests::meta_context

namespace caors::core {

template <> struct type_identity<tests::meta_context::context_identity_type> {
  [[nodiscard]] static constexpr std::string_view name() noexcept {
    return "caors.test.meta.context.identity";
  }

  [[nodiscard]] static constexpr base::guid guid() noexcept {
    return tests::meta_context::context_identity_guid;
  }
};

} // namespace caors::core

using namespace caors::tests::meta_context;

TEST_CASE("冻结代按身份查询和枚举只返回本代登记的类型", "[meta]") {
  namespace meta = caors::meta;
  meta::registry_builder builder;
  REQUIRE_FALSE(builder.type<context_identity_type>(context_identity_guid).commit());
  REQUIRE_FALSE(builder.type<context_local_type>(caors::guid::nil()).commit());
  auto generation = builder.build();
  REQUIRE(generation);
  const auto target = generation->resolve<context_identity_type>();
  REQUIRE(target.registered());
  CHECK(generation->resolve(target.id()).same_context_type(target));
  CHECK(generation->resolve(context_identity_guid).same_context_type(target));
  CHECK(generation->resolve(target.name()).same_context_type(target));
  CHECK(generation->resolve(target.name().view()).same_context_type(target));
  CHECK_FALSE(generation->resolve("caors.test.meta.context.unknown"));
  CHECK_FALSE(caors::string_name::find("caors.test.meta.context.unknown"));
  CHECK_FALSE(generation->resolve(caors::guid::nil()));
  CHECK_FALSE(generation->resolve(caors::runtime_type_of<int>()));
  CHECK(generation->owns(generation->resolve<int>()));
  CHECK_FALSE(generation->owns(meta::resolve<int>()));
  const auto all = generation->types();
  REQUIRE(all.size() == 2);
  CHECK(all[0].id() != all[1].id());
  for (const auto& t : all) {
    CHECK(generation->owns(t));
    CHECK((t.id() == target.id() || t.id() == caors::runtime_type_of<context_local_type>()));
  }
  const meta::registry_ref empty;
  CHECK(empty.types().empty());
  CHECK_FALSE(empty.resolve(target.id()));
}

TEST_CASE("meta context - local registry isolates registered type data", "[meta]") {
  caors::meta::registry registry;
  caors::meta::context ctx{registry};

  const caors::meta::type static_type = caors::meta::resolve<context_local_type>(ctx);
  REQUIRE(static_type);
  CHECK_FALSE(static_type.registered());

  REQUIRE(caors::registration::type_<context_local_type>(ctx, "caors.test.meta.context.local")
              .commit() == caors::error{});

  const caors::meta::type local = caors::meta::find<context_local_type>(ctx);
  REQUIRE(local);
  CHECK(local.registered());
  CHECK(local.name() == "caors.test.meta.context.local");
  CHECK(caors::meta::find(ctx, "caors.test.meta.context.local").id() == local.id());
  CHECK(caors::meta::id(ctx, "caors.test.meta.context.local") == local.id());

  CHECK_FALSE(caors::meta::find<context_local_type>());
  CHECK_FALSE(caors::meta::find("caors.test.meta.context.local"));
}

TEST_CASE("meta context - typed find does not mutate local registry", "[meta]") {
  caors::meta::registry registry;
  caors::meta::context ctx{registry};

  CHECK(registry.size() == 0);
  CHECK_FALSE(caors::meta::find<context_find_only_type>(ctx));
  CHECK(registry.size() == 0);

  const caors::meta::type static_type = caors::meta::resolve<context_find_only_type>(ctx);
  REQUIRE(static_type);
  CHECK_FALSE(static_type.registered());
  CHECK(registry.size() == 0);
}

TEST_CASE("meta context - 类型化元数据只在所属注册表可见", "[meta]") {
  caors::meta::registry registry;
  caors::meta::context ctx{registry};

  const context_capability capability{42};
  REQUIRE(
      caors::registration::type_<context_capability_type>(ctx, "caors.test.meta.context.capability")
          .metadata(capability)
          .commit() == caors::error{});

  const caors::meta::type local = caors::meta::find<context_capability_type>(ctx);
  REQUIRE(local);
  const context_capability* found = local.metadata().find<context_capability>();
  REQUIRE(found != nullptr);
  CHECK(found->value == 42);

  CHECK_FALSE(caors::meta::find<context_capability_type>());
  CHECK(caors::meta::resolve<context_capability_type>().metadata().find<context_capability>() ==
        nullptr);
}

TEST_CASE("meta context - static identity is shared by independent registries", "[meta]") {
  caors::meta::registry first_registry;
  caors::meta::registry second_registry;
  caors::meta::context first{first_registry};
  caors::meta::context second{second_registry};

  REQUIRE(
      caors::registration::type_<context_identity_type>(first, "caors.test.meta.context.identity")
          .commit() == caors::error{});
  REQUIRE(
      caors::registration::type_<context_identity_type>(second, "caors.test.meta.context.identity")
          .commit() == caors::error{});

  const caors::meta::type first_type = caors::meta::find<context_identity_type>(first);
  const caors::meta::type second_type = caors::meta::find<context_identity_type>(second);
  REQUIRE(first_type);
  REQUIRE(second_type);
  CHECK(first_type.id() == second_type.id());
  CHECK(first_type.name() == second_type.name());
  CHECK(first_type.guid() == context_identity_guid);
  CHECK(second_type.guid() == context_identity_guid);
  CHECK(first_registry.size() == 1);
  CHECK(second_registry.size() == 1);
}
