// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/identity_reference.h"
#include "caors/meta/cap/identity_reference/model.h"
#include "caors/meta/cap/scalar.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/plan_set.h"

#include <catch2/catch_all.hpp>

namespace identity_reference_test {
struct domain {};
struct target {};
struct reference {
  caors::guid id{};
};
struct adapter {
  static constexpr bool enabled = true;
  using value_type = reference;
  using target_type = target;
  using domain_type = domain;
  static caors::guid read(const reference& r) { return r.id; }
  static bool write(reference& r, caors::guid id) {
    r.id = id;
    return true;
  }
};
struct resource_domain {};
struct resource_adapter : adapter {
  using domain_type = resource_domain;
};
} // namespace identity_reference_test

namespace {
struct position {
  float x;
};
struct actor {
  position location;
  int transient;
  int score() const { return transient + 1; }
};

constexpr auto position_id = caors::guid::literal("78618fa3-3339-46df-a002-93245574c021");
constexpr auto actor_id = caors::guid::literal("78618fa3-3339-46df-a002-93245574c022");

caors::meta::registry_ref generation() {
  using namespace caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types.type<position>(caors::stable_type_id{position_id}, "position")
              .property<&position::x>("x")
              .metadata(record{record_policy::all})
              .commit()
              .ok());
  REQUIRE(types.type<actor>(caors::stable_type_id{actor_id}, "actor")
              .property<&actor::location>("location")(field{"$type"})
              .property<&actor::transient>("transient")
              .property<&actor::score>("score")(field{})
              .metadata(record{})
              .commit()
              .ok());
  auto result = types.build();
  REQUIRE(result);
  return *result;
}

TEST_CASE("从本代显式根采集授权字段并写出自描述文档", "[serialization]") {
  using namespace caors;
  const auto registry = generation();
  serialization::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<actor>().ok());
  auto compiled = plans.build();
  REQUIRE(compiled);
  auto plan = compiled->find(registry.resolve<actor>());
  REQUIRE(plan);
  actor source{{1.25F}, 6};
  auto value = plan->capture(meta::make_any_ref(registry.resolve<actor>(), source));
  REQUIRE(value);
  CHECK_FALSE(
      plan->capture(meta::make_any_ref(registry.resolve<actor>(), source), {.max_depth = 2}));
  CHECK_FALSE(
      plan->capture(meta::make_any_ref(registry.resolve<actor>(), source), {.max_nodes = 3}));
  source.transient = 0;
  auto encoded = serialization::json::encode(*value);
  REQUIRE(encoded);
  CHECK(
      *encoded ==
      R"({"$format":"caors.value","$version":1,"$value":{"$kind":"record","$type":"78618fa3-3339-46df-a002-93245574c022","$value":{"$type":{"$kind":"record","$type":"78618fa3-3339-46df-a002-93245574c021","$value":{"x":{"$kind":"f32","$value":1.25}}},"score":{"$kind":"i64","$value":"7"}}}})");
  auto decoded = serialization::json::decode(*encoded);
  REQUIRE(decoded);
  CHECK(*decoded == *value);
  CHECK_FALSE(plan->capture(meta::make_any_ref(registry.resolve<position>(), source.location)));
  auto other = generation();
  CHECK(plans.add_root(other.resolve<actor>()).failed());
  CHECK_FALSE(plan->capture(meta::make_any_ref(other.resolve<actor>(), source)));
  CHECK(plan->capture(meta::make_any_ref(registry.resolve<actor>(), source)));
}

TEST_CASE("可达字段没有持久化策略时构建失败并返回字段位置", "[serialization]") {
  using namespace caors;
  meta::registry_builder types;
  REQUIRE(types.type<actor>(caors::stable_type_id{actor_id}, "actor")
              .property<&actor::location>("location")
              .metadata(serialization::record{serialization::record_policy::all})
              .commit()
              .ok());
  auto registry = types.build();
  REQUIRE(registry);
  serialization::plan_set_builder builder{*registry};
  REQUIRE(builder.add_root<actor>().ok());
  auto plans = builder.build();
  REQUIRE_FALSE(plans);
  CHECK(plans.error().path == caors::vector<caors::string>{"location"});
}
} // namespace

TEST_CASE("领域引用只读写 GUID 并保留同代目标描述", "[meta][serialization][capability]") {
  using namespace caors;
  using namespace caors::serialization;
  using native = identity_reference_test::reference;
  using contract = meta::cap::identity_reference;
  using model = meta::cap::model<contract, identity_reference_test::adapter>;
  constexpr auto type_id = guid::literal("5e368754-da98-4fac-9392-5279a977ece0");
  constexpr auto absent = guid::literal("1058d744-12c8-4f32-8690-7813f1c703ba");
  meta::registry_builder builder;
  REQUIRE(builder
              .type<identity_reference_test::domain>(
                  caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"))
              .commit()
              .ok());
  REQUIRE(builder
              .type<identity_reference_test::target>(
                  caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"))
              .commit()
              .ok());
  REQUIRE(builder.type<native>(caors::stable_type_id{type_id})
              .capability<contract>(model::make())
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<native>();
  auto facade = type.capability<contract>();
  REQUIRE(facade);
  CHECK(facade.domain() == caors::type_id_of<identity_reference_test::domain>());
  using resource_model = meta::cap::model<contract, identity_reference_test::resource_adapter>;
  const auto resource_binding = resource_model::make();
  CHECK(resource_binding.data.domain ==
        caors::type_id_of<identity_reference_test::resource_domain>());
  CHECK(resource_binding.data.domain != facade.domain());
  CHECK(
      facade.target_type().same_context_type(registry.resolve<identity_reference_test::target>()));
  native ref;
  auto host = meta::make_any_ref(type, ref);
  auto view = host.capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK(view->as_const().read().value() == guid{});
  REQUIRE(view->write(absent));
  plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root(type, plan_operation::capture | plan_operation::construct |
                                  plan_operation::restore_into)
              .ok());
  const auto compiled_plans = plans.build().value();
  auto root = compiled_plans.find(type).value();
  CHECK(root.capture(host).value() == caors::value{absent});
  auto built = root.construct(caors::value{absent});
  REQUIRE(built);
  CHECK(built->try_cast<const native>()->id == absent);
  CHECK_FALSE(root.restore_into(host, caors::value{}));
  CHECK(ref.id == absent);
  REQUIRE(root.restore_into(host, caors::value{guid{}}));
  CHECK(view->read().value() == guid{});
  CHECK(root.capture(host).value() == caors::value{guid{}});
  const auto other = meta::registry_builder{}.build().value();
  CHECK_FALSE(facade.bind(meta::make_any_ref(other.resolve<native>(), ref)));
}

TEST_CASE("只读引用绑定支持采集，拒绝要求写入的计划", "[serialization][capability]") {
  using namespace caors;
  using namespace caors::serialization;
  using native = identity_reference_test::reference;
  using contract = meta::cap::identity_reference;
  auto binding = meta::cap::model<contract, identity_reference_test::adapter>::make();
  binding.ops.write = nullptr;
  meta::registry_builder builder;
  const auto missing = GENERATE(0, 1, 2);
  if (missing != 1)
    REQUIRE(builder
                .type<identity_reference_test::domain>(
                    caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"))
                .commit()
                .ok());
  if (missing != 2)
    REQUIRE(builder
                .type<identity_reference_test::target>(
                    caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"))
                .commit()
                .ok());
  REQUIRE(
      builder.type<native>(caors::stable_type_id::literal("efb25603-f331-4ddc-aa08-9a3885190c40"))
          .capability<contract>(binding)
          .commit()
          .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<native>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture).ok());
  if (missing) {
    CHECK_FALSE(plans.build());
    return;
  }
  REQUIRE(plans.build());
  REQUIRE(plans.add_root(type, plan_operation::restore_into).ok());
  CHECK_FALSE(plans.build());
}

namespace {
struct shifted_float {
  static constexpr bool enabled = true;
  using value_type = float;
  using canonical_type = float;
  static bool read(const float& source, float& value) noexcept {
    value = source + 1.0f;
    return true;
  }
  static bool write(float& target, float value) noexcept {
    target = value - 1.0f;
    return true;
  }
};
} // namespace

TEST_CASE("标量视图与序列化计划共用覆盖绑定并区分浮点精度", "[serialization][capability]") {
  using namespace caors;
  using namespace caors::serialization;
  using contract = meta::cap::scalar;
  meta::registry_builder builder;
  auto binding = meta::cap::model<contract, shifted_float>::make();
  REQUIRE(
      builder.type<float>()
          .capability<contract>(binding)
          .commit()
          .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<float>();
  CHECK(type.stable_id() == caors::declared_stable_type_id<float>());
  CHECK(type.name() == "f32");
  float number = 41.0f;
  auto host = meta::make_any_ref(type, number);
  auto view = host.capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  float single = 0;
  double wide = 0;
  REQUIRE(view->as_const().read(single));
  CHECK(single == 42.0f);
  CHECK_FALSE(view->read(wide));
  CHECK_FALSE(view->write(8.0));
  CHECK(number == 41.0f);
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  const auto compiled_plans = plans.build().value();
  auto plan = compiled_plans.find(type).value();
  CHECK(plan.capture(host).value() == caors::value{42.0f});
  CHECK_FALSE(plan.restore_into(host, caors::value{8.0}));
  REQUIRE(plan.restore_into(host, caors::value{8.0f}));
  CHECK(number == 7.0f);
  CHECK_FALSE(registry.resolve<long double>().capability<contract>());
}

TEST_CASE("指针只提供反射；选中字段后仍须独立的持久化策略", "[serialization]") {
  using namespace caors;
  namespace ser = caors::serialization;
  struct links {
    int number = 5;
    int* raw = nullptr;
    std::shared_ptr<int> shared;
    std::unique_ptr<int> owned;
  };
  meta::registry_builder types;
  auto registration =
      types.type<links>(caors::stable_type_id::literal("fb915fcd-21d4-468d-bd94-ee1782531544"));
  registration.property<&links::number>("number")(ser::field{});
  registration.property<&links::raw>("raw");
  registration.property<&links::shared>("shared");
  registration.property<&links::owned>("owned");
  SECTION("默认只选显式字段") {
    REQUIRE(registration.metadata(ser::record{}).commit().ok());
    auto registry = types.build().value();
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<links>().ok());
    auto frozen = plans.build();
    REQUIRE(frozen);
    links object;
    auto type = registry.resolve<links>();
    auto captured = frozen->find(type).value().capture(meta::make_any_ref(type, object));
    REQUIRE(captured);
    REQUIRE(captured->as_record());
    CHECK(captured->as_record()->fields.size() == 1);
    CHECK(captured->as_record()->fields[0].name == "number");
    for (const auto& ptr : {registry.resolve<int*>(), registry.resolve<std::shared_ptr<int>>(),
                            registry.resolve<std::unique_ptr<int>>()}) {
      ser::plan_set_builder pointer_plan{registry};
      REQUIRE(pointer_plan.add_root(ptr).ok());
      auto rejected = pointer_plan.build();
      REQUIRE_FALSE(rejected);
      CHECK(rejected.error().cause == ser::errc::unsupported);
    }
  }
  SECTION("全选时编译报告具体不支持的字段") {
    REQUIRE(registration.metadata(ser::record{ser::record_policy::all}).commit().ok());
    auto registry = types.build().value();
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<links>().ok());
    auto rejected = plans.build();
    REQUIRE_FALSE(rejected);
    REQUIRE(rejected.error().path.size() == 1);
    CHECK(rejected.error().cause == ser::errc::unsupported);
  }
}
