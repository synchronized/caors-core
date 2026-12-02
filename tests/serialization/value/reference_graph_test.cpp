// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/type_identity.h"
#include "caors/meta/cap/identity_reference/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/value_json.h"

#include <catch2/catch_all.hpp>
#include <vector>

namespace graph_test {
struct domain {};
struct link {
  caors::guid id{};
  bool operator==(const link&) const = default;
};
struct node {
  caors::guid id;
  std::vector<link> links;
  bool operator==(const node&) const = default;
};
struct adapter {
  static constexpr bool enabled = true;
  using value_type = link;
  using target_type = node;
  using domain_type = domain;
  static caors::guid read(const link& ref) { return ref.id; }
  static bool write(link& ref, caors::guid id) {
    ref.id = id;
    return true;
  }
};
} // namespace graph_test

namespace caors::core {
template <> struct type_identity<graph_test::domain> {
  static constexpr std::string_view shared_key = "test.caors.graph";
};
} // namespace caors::core

TEST_CASE("引用图往返保留环、重复引用、空引用与未加载目标", "[serialization][capability]") {
  using namespace caors;
  using namespace caors::serialization;
  using graph = std::vector<graph_test::node>;
  using contract = meta::cap::identity_reference;
  meta::registry_builder builder;
  REQUIRE_FALSE(
      builder.type<graph_test::link>(guid::literal("5e368754-da98-4fac-9392-5279a977ecc7"))
          .capability<contract>(meta::cap::capability_model<contract, graph_test::adapter>::make())
          .commit());
  REQUIRE_FALSE(
      builder.type<graph_test::node>(guid::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"))
          .property<&graph_test::node::id>("id")
          .property<&graph_test::node::links>("links")
          .metadata(record{record_policy::all})
          .commit());
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<graph>(plan_operation::capture | plan_operation::construct));
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto root = frozen->find(registry.resolve<graph>()).value();
  constexpr auto a = guid::literal("ea298df7-908f-48db-acfa-bdb0ac96e11b");
  constexpr auto b = guid::literal("3cb9de47-4650-46e6-81dc-f1f96a57608c");
  constexpr auto unknown = guid::literal("487f1419-bbe1-4fe5-982a-54984c74bac6");
  const graph nodes{{a, {{b}, {b}, {}}}, {b, {{a}, {unknown}}}};
  auto captured = root.capture(meta::any_ref::from(registry.resolve<graph>(), &nodes));
  REQUIRE(captured);
  auto json = encode_value_json(*captured);
  REQUIRE(json);
  auto decoded = decode_value_json(*json);
  REQUIRE(decoded);
  auto restored = root.construct(*decoded);
  REQUIRE(restored);
  const auto* copy = restored->try_get<graph>();
  REQUIRE(copy);
  CHECK(*copy == nodes);
}
