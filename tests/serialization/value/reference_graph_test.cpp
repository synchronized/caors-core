// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/type_identity.h"
#include "caors/core/value/path.h"
#include "caors/meta/cap/identity_reference/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_set.h"

#include <array>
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

struct item {
  caors::guid id;
  link target;
};
struct item_codec {
  using codec = caors::serialization::cap::codec;
  static constexpr bool nullable = false;
  static codec::reference_fields references() { return {codec::field<link>("target")}; }
  static caors::serialization::data_schema schema() {
    using namespace caors::serialization;
    return data_schema::build(std::array<schema_node, 2>{
                                  schema_record{{}, 0, {{"id", 1, true}, {"target", 1, false}}},
                                  caors::core::value_kind::guid})
        .value();
  }
  static caors::error write(caors::serialization::writer& out, const item& value,
                            caors::serialization::codec_write_context& ctx) {
    if (auto e = out.begin_record({}, 2))
      return e;
    if (auto e = out.field("id"))
      return e;
    if (auto e = out.write_guid(value.id))
      return e;
    if (auto e = ctx.write_field("target", value.target))
      return e;
    return out.end_record();
  }
};
} // namespace graph_test

namespace caors::core {
template <> struct type_identity<graph_test::domain> {
  static constexpr std::string_view shared_key = "test.caors.graph";
};
} // namespace caors::core

TEST_CASE("Codec 显式委托的字段使用同代子计划扫描", "[serialization][codec]") {
  using namespace caors;
  using namespace caors::serialization;
  using codec = serialization::cap::codec;
  using link_type = graph_test::link;
  using contract = meta::cap::identity_reference;
  meta::registry_builder builder;
  REQUIRE_FALSE(
      builder.type<link_type>(guid::literal("5e368754-da98-4fac-9392-5279a977ecc7"))
          .capability<contract>(meta::cap::capability_model<contract, graph_test::adapter>::make())
          .commit());
  auto binding = codec::of<graph_test::item, graph_test::item_codec, link_type>();
  caors::error expected;
  base::string field = "target";
  SECTION("扫描指向未加载对象的字段") {}
  SECTION("冻结时拒绝未声明的子类型") {
    binding.data.dependencies.clear();
    expected = serialization::errc::unsupported;
  }
  SECTION("冻结时拒绝重复字段") {
    binding.data.references->push_back(codec::field<link_type>("target"));
    expected = serialization::errc::duplicate_field;
  }
  SECTION("冻结时拒绝契约中不存在的字段") {
    binding.data.references = codec::reference_fields{codec::field<link_type>("missing")};
    expected = serialization::errc::invalid_field;
    field = "missing";
  }
  REQUIRE_FALSE(
      builder.type<graph_test::item>(guid::literal("b5379879-f7cd-4d25-af47-b91a14f74020"))
          .capability(std::move(binding))
          .commit());
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<graph_test::item>());
  auto frozen = plans.build();
  if (expected) {
    REQUIRE_FALSE(frozen);
    CHECK(frozen.error().cause == expected);
    CHECK(frozen.error().path == base::vector<base::string>{field});
    return;
  }
  REQUIRE(frozen);
  auto type = registry.resolve<graph_test::item>();
  auto root = frozen->find(type).value();
  constexpr auto id = guid::literal("ea298df7-908f-48db-acfa-bdb0ac96e11b");
  const graph_test::item item{id, {id}};
  auto verify = [&](reader_node in) {
    auto hits = root.scan_references(in, {.max_depth = 2, .max_nodes = 3});
    REQUIRE(hits);
    REQUIRE(hits->size() == 1);
    CHECK(hits->front().id == id);
    CHECK(hits->front().path == base::vector<base::string>{"target"});
    CHECK(hits->front().domain == *base::type_id_of<graph_test::domain>());
    CHECK(hits->front().target_type == registry.resolve<graph_test::node>().id());
  };
  auto text = json::encode(root, item).value();
  auto bytes = messagepack::encode(root, item).value();
  verify(json::open_reader(root, text).value()->root());
  verify(messagepack::open_reader(root, bytes.view()).value()->root());
  auto input = root.capture(meta::make_any_ref(type, item)).value();
  CHECK_FALSE(root.scan_references(input, {.max_nodes = 2}));
  auto absent =
      core::value::record({}, std::array{core::record_field{"id", core::value{id}}}).value();
  REQUIRE(root.scan_references(absent).value().empty());
  auto malformed =
      core::replace_path(input, core::value_path{core::property_step{"target"}}, core::value{false})
          .value();
  auto bad = root.scan_references(malformed);
  REQUIRE_FALSE(bad);
  CHECK(bad.error().path == base::vector<base::string>{"target"});
}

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
