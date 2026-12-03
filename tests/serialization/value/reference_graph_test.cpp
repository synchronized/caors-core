// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/type_identity.h"
#include "caors/core/value/path.h"
#include "caors/meta/cap/identity_reference/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/plan_set.h"

#include <catch2/catch_all.hpp>
#include <map>
#include <optional>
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
  using link_map = std::map<int, std::optional<graph_test::link>>;
  REQUIRE_FALSE(plans.add_root<link_map>());
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto root = frozen->find(registry.resolve<graph>()).value();
  constexpr auto a = guid::literal("ea298df7-908f-48db-acfa-bdb0ac96e11b");
  constexpr auto b = guid::literal("3cb9de47-4650-46e6-81dc-f1f96a57608c");
  constexpr auto unknown = guid::literal("487f1419-bbe1-4fe5-982a-54984c74bac6");
  const graph nodes{{a, {{b}, {b}, {}}}, {b, {{a}, {unknown}}}};
  auto captured = root.capture(meta::any_ref::from(registry.resolve<graph>(), &nodes));
  REQUIRE(captured);
  auto json = json::encode(*captured);
  REQUIRE(json);
  auto decoded = json::decode(*json);
  REQUIRE(decoded);
  const auto verify_scan = [&](reader_node input) {
    auto hits = root.scan_references(input);
    REQUIRE(hits);
    REQUIRE(hits->size() == 4);
    CHECK((*hits)[0].id == b);
    CHECK((*hits)[1].id == b);
    CHECK((*hits)[2].id == a);
    CHECK((*hits)[3].id == unknown);
    CHECK((*hits)[0].path == base::vector<base::string>{"0", "links", "0"});
    CHECK((*hits)[1].path == base::vector<base::string>{"0", "links", "1"});
    CHECK((*hits)[2].path == base::vector<base::string>{"1", "links", "0"});
    CHECK((*hits)[3].path == base::vector<base::string>{"1", "links", "1"});
    for (const auto& hit : *hits) {
      CHECK(hit.domain == *base::type_id_of<graph_test::domain>());
      CHECK(hit.target_type == registry.resolve<graph_test::node>().id());
    }
  };
  verify_scan(reader_node{*decoded});
  auto text = json::encode(root, nodes);
  REQUIRE(text);
  auto reader = json::open_reader(root, *text);
  REQUIRE(reader);
  verify_scan((*reader)->root());

  auto limited = root.scan_references(*decoded, {.max_depth = 3});
  REQUIRE_FALSE(limited);
  CHECK(limited.error().cause == serialization::errc::recursion_limit);
  CHECK(limited.error().path == base::vector<base::string>{"0", "links", "0"});
  auto exhausted = root.scan_references(*decoded, {.max_nodes = 7});
  REQUIRE_FALSE(exhausted);
  CHECK(exhausted.error().cause == std::make_error_code(std::errc::value_too_large));

  const core::value_path last_link{core::index_step{1}, core::property_step{"links"},
                                   core::index_step{1}};
  auto corrupt = core::replace_path(*decoded, last_link, core::value{false});
  REQUIRE(corrupt);
  auto invalid = root.scan_references(*corrupt);
  REQUIRE_FALSE(invalid);
  CHECK(invalid.error().cause == serialization::errc::invalid_type);
  CHECK(invalid.error().path == base::vector<base::string>{"1", "links", "1"});

  auto map_type = registry.resolve<link_map>();
  auto map_plan = frozen->find(map_type).value();
  const link_map mapped{{1, std::nullopt}, {2, graph_test::link{b}}};
  auto mapped_value = map_plan.capture(meta::make_any_ref(map_type, mapped));
  REQUIRE(mapped_value);
  auto mapped_hits = map_plan.scan_references(*mapped_value);
  REQUIRE(mapped_hits);
  REQUIRE(mapped_hits->size() == 1);
  CHECK(mapped_hits->front().id == b);
  CHECK(mapped_hits->front().path == base::vector<base::string>{"1", "value"});

  auto restored = root.construct(*decoded);
  REQUIRE(restored);
  const auto* copy = restored->try_get<graph>();
  REQUIRE(copy);
  CHECK(*copy == nodes);
}
