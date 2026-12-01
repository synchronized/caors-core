// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/value_json.h"

#include <catch2/catch_all.hpp>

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
  REQUIRE_FALSE(types.type<position>(position_id, "position")
                    .property<&position::x>("x")
                    .metadata(record{record_policy::all})
                    .commit());
  REQUIRE_FALSE(types.type<actor>(actor_id, "actor")
                    .property<&actor::location>("location", field{"$type"})
                    .property<&actor::transient>("transient")
                    .property<&actor::score>("score", field{})
                    .metadata(record{})
                    .commit());
  auto result = types.build();
  REQUIRE(result);
  return *result;
}

TEST_CASE("从本代显式根采集授权字段并写出自描述文档", "[serialization]") {
  using namespace caors;
  const auto registry = generation();
  serialization::plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<actor>());
  auto compiled = plans.build();
  REQUIRE(compiled);
  auto plan = compiled->find(registry.resolve<actor>());
  REQUIRE(plan);
  actor source{{1.25F}, 6};
  auto value = plan->capture(meta::any_ref::from(registry.resolve<actor>(), &source));
  REQUIRE(value);
  CHECK_FALSE(
      plan->capture(meta::any_ref::from(registry.resolve<actor>(), &source), {.max_depth = 2}));
  CHECK_FALSE(
      plan->capture(meta::any_ref::from(registry.resolve<actor>(), &source), {.max_nodes = 3}));
  source.transient = 0;
  auto encoded = serialization::encode_value_json(*value);
  REQUIRE(encoded);
  CHECK(
      *encoded ==
      R"({"$format":"caors.value","$version":1,"$value":{"$kind":"record","$type":"78618fa3-3339-46df-a002-93245574c022","$value":{"$type":{"$kind":"record","$type":"78618fa3-3339-46df-a002-93245574c021","$value":{"x":{"$kind":"f32","$value":1.25}}},"score":{"$kind":"i64","$value":"7"}}}})");
  auto decoded = serialization::decode_value_json(*encoded);
  REQUIRE(decoded);
  CHECK(*decoded == *value);
  CHECK_FALSE(plan->capture(meta::any_ref::from(registry.resolve<position>(), &source.location)));
  auto other = generation();
  CHECK(plans.add_root(other.resolve<actor>()));
  CHECK_FALSE(plan->capture(meta::any_ref::from(other.resolve<actor>(), &source)));
}

TEST_CASE("可达字段没有持久化策略时构建失败并返回字段位置", "[serialization]") {
  using namespace caors;
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<actor>(actor_id, "actor")
                    .property<&actor::location>("location")
                    .metadata(serialization::record{serialization::record_policy::all})
                    .commit());
  auto registry = types.build();
  REQUIRE(registry);
  serialization::plan_set_builder builder{*registry};
  REQUIRE_FALSE(builder.add_root<actor>());
  auto plans = builder.build();
  REQUIRE_FALSE(plans);
  CHECK(plans.error().path == base::vector<base::string>{"location"});
}
} // namespace
