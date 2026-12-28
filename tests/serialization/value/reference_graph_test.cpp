// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/path.h"
#include "caors/meta/cap/identity_reference/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/yaml.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace graph_test {
struct domain {};
struct link {
  caors::guid id{};
  auto operator<=>(const link&) const = default;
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
                                  caors::value_kind::guid})
        .value();
  }
  static caors::error write(caors::serialization::writer& out, const item& value,
                            caors::serialization::codec_write_context& ctx) {
    if (auto e = out.begin_record({}, 2); e.failed())
      return e;
    if (auto e = out.field("id"); e.failed())
      return e;
    if (auto e = out.write_guid(value.id); e.failed())
      return e;
    if (auto e = ctx.write_field("target", value.target); e.failed())
      return e;
    return out.end_record();
  }
};

void check_offline(const caors::serialization::plan& root, const caors::value& input) {
  using namespace caors::serialization;
  const auto native = root.scan_references(input).value();
  const auto doc = encode_schema(root.export_schema().value()).value();
  const auto check = [&](const caors::value& document) {
    auto schema = decode_schema(document);
    REQUIRE(schema);
    auto hits = schema->scan_references(input);
    REQUIRE(hits);
    REQUIRE(hits->size() == native.size());
    for (std::size_t i = 0; i < native.size(); ++i) {
      const auto& hit = (*hits)[i];
      CHECK(hit.id == native[i].id);
      CHECK(hit.declaration == native[i].declaration);
      CHECK(hit.declaration.domain ==
            caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"));
      CHECK(hit.declaration.target ==
            caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"));
      auto loc = native[i].locate(reader_node{input}).value();
      CHECK(hit.location.map_key == loc.map_key);
      CHECK(caors::encode_value_path(hit.location.path).value() ==
            caors::encode_value_path(loc.path).value());
    }
    CHECK(json::decode(*schema, json::encode(*schema, input).value()).value() == input);
    CHECK(yaml::decode(*schema, yaml::encode(*schema, input).value()).value() == input);
    CHECK(
        messagepack::decode(*schema, messagepack::encode(*schema, input).value().view()).value() ==
        input);
  };
  check(json::decode(json::encode(doc).value()).value());
  check(yaml::decode(yaml::encode(doc).value()).value());
  check(messagepack::decode(messagepack::encode(doc).value().view()).value());
}
} // namespace graph_test

TEST_CASE("Codec 显式委托的字段使用同代子计划扫描", "[serialization][codec]") {
  using namespace caors;
  using namespace caors::serialization;
  using codec = serialization::cap::codec;
  using link_type = graph_test::link;
  using contract = meta::cap::identity_reference;
  meta::registry_builder builder;
  REQUIRE(builder
              .type<graph_test::domain>(
                  caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"))
              .commit()
              .ok());
  REQUIRE(builder
              .type<graph_test::node>(
                  caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"))
              .commit()
              .ok());
  REQUIRE(
      builder
          .type<link_type>(caors::stable_type_id::literal("5e368754-da98-4fac-9392-5279a977ecc7"))
          .capability<contract>(meta::cap::model<contract, graph_test::adapter>::make())
          .commit()
          .ok());
  auto binding = codec::of<graph_test::item, graph_test::item_codec, link_type>();
  caors::error expected;
  caors::string field = "target";
  SECTION("扫描指向未加载对象的字段") {}
  SECTION("未委托字段不能单方面声明引用") {
    binding.data.schema =
        data_schema::build(
            std::array<schema_node, 3>{
                schema_record{{}, 0, {{"id", 1, true}, {"target", 2, false}}},
                schema_reference{stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"),
                                 stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b")},
                value_kind::guid})
            .value();
    expected = serialization::errc::invalid_type;
    field.clear();
  }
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
  REQUIRE(builder
              .type<graph_test::item>(
                  caors::stable_type_id::literal("b5379879-f7cd-4d25-af47-b91a14f74020"))
              .capability(std::move(binding))
              .commit()
              .ok());
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root<graph_test::item>().ok());
  auto frozen = plans.build();
  if (expected.failed()) {
    REQUIRE_FALSE(frozen);
    CHECK(frozen.error().cause == expected);
    if (field.empty())
      CHECK(frozen.error().path.empty());
    else
      CHECK(frozen.error().path == caors::vector<caors::string>{field});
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
    CHECK(hits->front().path == caors::vector<caors::string>{"target"});
    CHECK(hits->front().domain == caors::type_id_of<graph_test::domain>());
    CHECK(hits->front().target_type == registry.resolve<graph_test::node>().id());
  };
  auto text = json::encode(root, item).value();
  auto bytes = messagepack::encode(root, item).value();
  verify(json::open_reader(root, text).value()->root());
  verify(messagepack::open_reader(root, bytes.view()).value()->root());
  auto input = root.capture(meta::make_any_ref(type, item)).value();
  graph_test::check_offline(root, input);
  CHECK_FALSE(root.scan_references(input, {.max_nodes = 2}));
  auto absent =
      caors::value::record({}, std::array{caors::record_field{"id", caors::value{id}}}).value();
  graph_test::check_offline(root, absent);
  REQUIRE(root.scan_references(absent).value().empty());
  auto malformed = caors::replace_path(input, caors::value_path{caors::property_step{"target"}},
                                       caors::value{false})
                       .value();
  auto bad = root.scan_references(malformed);
  REQUIRE_FALSE(bad);
  CHECK(bad.error().path == caors::vector<caors::string>{"target"});
}

TEST_CASE("引用图往返保留环、重复引用、空引用与未加载目标", "[serialization][capability]") {
  using namespace caors;
  using namespace caors::serialization;
  using graph = std::vector<graph_test::node>;
  using contract = meta::cap::identity_reference;
  meta::registry_builder builder;
  REQUIRE(builder
              .type<graph_test::domain>(
                  caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"))
              .commit()
              .ok());
  REQUIRE(builder
              .type<graph_test::link>(
                  caors::stable_type_id::literal("5e368754-da98-4fac-9392-5279a977ecc7"))
              .capability<contract>(meta::cap::model<contract, graph_test::adapter>::make())
              .commit()
              .ok());
  REQUIRE(builder
              .type<graph_test::node>(
                  caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b"))
              .property<&graph_test::node::id>("id")
              .property<&graph_test::node::links>("links")
              .metadata(record{record_policy::all})
              .commit()
              .ok());
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root<graph>(plan_operation::capture | plan_operation::construct).ok());
  using link_map = std::map<int, std::optional<graph_test::link>>;
  REQUIRE(plans.add_root<link_map>().ok());
  using links = std::set<graph_test::link>;
  using pairs = std::map<graph_test::link, graph_test::link>;
  REQUIRE(plans.add_root<links>().ok());
  REQUIRE(plans.add_root<pairs>().ok());
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto root = frozen->find(registry.resolve<graph>()).value();
  constexpr auto a = guid::literal("ea298df7-908f-48db-acfa-bdb0ac96e11b");
  constexpr auto b = guid::literal("3cb9de47-4650-46e6-81dc-f1f96a57608c");
  constexpr auto unknown = guid::literal("487f1419-bbe1-4fe5-982a-54984c74bac6");
  const auto check_keys = [&]<class T>(const T& data) {
    const auto type = registry.resolve<T>();
    auto plan = frozen->find(type).value();
    auto input = plan.capture(meta::make_any_ref(type, data)).value();
    graph_test::check_offline(plan, input);
  };
  check_keys(links{{a}, {b}, {}});
  check_keys(pairs{{{a}, {b}}});
  const graph nodes{{a, {{b}, {b}, {}}}, {b, {{a}, {unknown}}}};
  auto captured = root.capture(meta::make_any_ref(registry.resolve<graph>(), nodes));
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
    CHECK((*hits)[0].path == caors::vector<caors::string>{"0", "links", "0"});
    CHECK((*hits)[1].path == caors::vector<caors::string>{"0", "links", "1"});
    CHECK((*hits)[2].path == caors::vector<caors::string>{"1", "links", "0"});
    CHECK((*hits)[3].path == caors::vector<caors::string>{"1", "links", "1"});
    for (const auto& hit : *hits) {
      auto location = hit.locate(input);
      REQUIRE(location);
      CHECK_FALSE(location->map_key);
      auto target = caors::read_path(*decoded, location->path);
      REQUIRE(target);
      CHECK(*target == caors::value{hit.id});
      CHECK(hit.domain == caors::type_id_of<graph_test::domain>());
      CHECK(hit.target_type == registry.resolve<graph_test::node>().id());
    }
  };
  graph_test::check_offline(root, *decoded);
  verify_scan(reader_node{*decoded});
  auto text = json::encode(root, nodes);
  REQUIRE(text);
  auto reader = json::open_reader(root, *text);
  REQUIRE(reader);
  verify_scan((*reader)->root());

  auto limited = root.scan_references(*decoded, {.max_depth = 3});
  REQUIRE_FALSE(limited);
  CHECK(limited.error().cause == serialization::errc::recursion_limit);
  CHECK(limited.error().path == caors::vector<caors::string>{"0", "links", "0"});
  auto exhausted = root.scan_references(*decoded, {.max_nodes = 7});
  REQUIRE_FALSE(exhausted);
  CHECK(exhausted.error().cause == std::make_error_code(std::errc::value_too_large));

  const caors::value_path last_link{caors::index_step{1}, caors::property_step{"links"},
                                    caors::index_step{1}};
  auto corrupt = caors::replace_path(*decoded, last_link, caors::value{false});
  REQUIRE(corrupt);
  auto invalid = root.scan_references(*corrupt);
  REQUIRE_FALSE(invalid);
  CHECK(invalid.error().cause == serialization::errc::invalid_type);
  CHECK(invalid.error().path == caors::vector<caors::string>{"1", "links", "1"});

  auto map_type = registry.resolve<link_map>();
  auto map_plan = frozen->find(map_type).value();
  const link_map mapped{{1, std::nullopt}, {2, graph_test::link{b}}};
  auto mapped_value = map_plan.capture(meta::make_any_ref(map_type, mapped));
  REQUIRE(mapped_value);
  graph_test::check_offline(map_plan, *mapped_value);
  auto mapped_hits = map_plan.scan_references(*mapped_value);
  REQUIRE(mapped_hits);
  REQUIRE(mapped_hits->size() == 1);
  CHECK(mapped_hits->front().id == b);
  auto location = mapped_hits->front().locate(reader_node{*mapped_value});
  REQUIRE(location);
  REQUIRE(location->path.size() == 1);
  CHECK(std::holds_alternative<caors::key_step>(location->path.front()));
  CHECK(caors::read_path(*mapped_value, location->path).value() == caors::value{b});
  CHECK_FALSE(mapped_hits->front().locate(reader_node{*decoded}));
  CHECK(mapped_hits->front().path == caors::vector<caors::string>{"1", "value"});

  auto restored = root.construct(*decoded);
  REQUIRE(restored);
  const auto* copy = restored->try_cast<const graph>();
  REQUIRE(copy);
  CHECK(*copy == nodes);
}

TEST_CASE("复合引用地址区分实例路径、对象身份和映射键", "[serialization][capability]") {
  using namespace caors;
  namespace ser = caors::serialization;
  constexpr auto id = guid::literal("3cb9de47-4650-46e6-81dc-f1f96a57608c");
  constexpr auto instance = guid::literal("487f1419-bbe1-4fe5-982a-54984c74bac6");
  std::array fields{
      record_field{"object_id", caors::value{id}},
      record_field{"instance_path", *encode_value_path(value_path{identity_step{instance}})}};
  auto record = caors::value::record({}, fields);
  REQUIRE(record);
  auto branch = caors::value::tagged(scoped_tag{instance, 7}, *record);
  REQUIRE(branch);
  std::array elements{sequence_element{instance, *branch}};
  auto root = caors::value::sequence(sequence_mode::identified, elements);
  REQUIRE(root);
  ser::reference_occurrence hit{id, {}, {}, {"0", "7", "object_id"}};
  auto location = hit.locate(ser::reader_node{*root});
  REQUIRE(location);
  REQUIRE(location->path.size() == 3);
  CHECK(std::get<identity_step>(location->path[0]).identity == instance);
  CHECK(read_path(*root, location->path).value() == caors::value{id});
  hit.path[1] = "8";
  CHECK_FALSE(hit.locate(ser::reader_node{*root}));
  std::array entries{map_entry{caors::value{id}, caors::value{false}}};
  auto mapping = caors::value::map(entries);
  REQUIRE(mapping);
  hit.path = {"0", "key"};
  auto key = hit.locate(ser::reader_node{*mapping});
  REQUIRE(key);
  CHECK(key->map_key);
  CHECK(std::get<key_step>(key->path.back()).key == caors::value{id});
  auto members = caors::value::set(std::array{caors::value{id}}).value();
  CHECK_FALSE(hit.locate(ser::reader_node{members}));
  hit.path = {"0"};
  auto member = hit.locate(ser::reader_node{members});
  REQUIRE(member);
  CHECK_FALSE(member->map_key);
  REQUIRE(member->path.size() == 1);
  CHECK(std::get<key_step>(member->path.front()).key == caors::value{id});
  CHECK(read_path(members, member->path).value() == caors::value{id});
}

TEST_CASE("引用快照显式声明 GUID 存储并拒绝缺失或错误的存储类型", "[serialization][schema]") {
  using namespace caors::serialization;
  using caors::value;
  static_assert(schema_reference::storage == caors::value_kind::guid);
  const schema_reference ref{
      caors::stable_type_id::literal("44f4188c-23aa-4411-861d-b5edfd08893e"),
      caors::stable_type_id::literal("89616db3-7f3d-41cb-90ba-720bb120a44b")};
  const auto schema = data_schema::build(std::array<schema_node, 1>{ref}).value();
  const auto doc = encode_schema(schema).value();
  const caors::value_path node{caors::index_step{3}, caors::index_step{0}};
  auto storage = node;
  storage.emplace_back(caors::index_step{3});
  CHECK(caors::read_path(doc, storage).value() == value::text("guid").value());
  const auto missing =
      value::sequence(std::array{value::text("reference").value(), value{ref.domain.value()},
                                 value{ref.target.value()}})
          .value();
  CHECK_FALSE(decode_schema(caors::replace_path(doc, node, missing).value()));
  for (const auto& invalid : {value::text("string").value(), value{false}})
    CHECK_FALSE(decode_schema(caors::replace_path(doc, storage, invalid).value()));
}

TEST_CASE("独立快照按声明区分引用并拒绝不完整结果", "[serialization][schema]") {
  using namespace caors;
  using namespace caors::serialization;
  constexpr auto a = guid::literal("3cb9de47-4650-46e6-81dc-f1f96a57608c");
  constexpr auto b = guid::literal("487f1419-bbe1-4fe5-982a-54984c74bac6");
  const schema_reference first{stable_type_id{a}, stable_type_id{b}};
  const schema_reference second{stable_type_id{b}, stable_type_id{a}};
  CHECK_FALSE(data_schema::build(std::array<schema_node, 1>{schema_reference{{}, first.target}}));
  CHECK_FALSE(data_schema::build(std::array<schema_node, 1>{schema_reference{first.domain, {}}}));
  auto schema =
      data_schema::build(std::array<schema_node, 5>{schema_sequence{1, sequence_mode::identified},
                                                    schema_tagged{{{scoped_tag{a, 1}, 2}}},
                                                    schema_map{3, 4}, first, second})
          .value();
  auto wrap = [&](caors::value content) {
    auto map = caors::value::map(std::array{map_entry{caors::value{a}, content}}).value();
    auto tag = caors::value::tagged(scoped_tag{a, 1}, map).value();
    return caors::value::sequence(sequence_mode::identified, std::array{sequence_element{b, tag}})
        .value();
  };
  auto input = wrap(caors::value{a});
  auto restored = decode_schema(encode_schema(schema).value()).value();
  auto hits = restored.scan_references(input).value();
  REQUIRE(hits.size() == 2);
  CHECK(hits[0].declaration == first);
  CHECK(hits[0].location.map_key);
  CHECK(hits[1].declaration == second);
  CHECK_FALSE(hits[1].location.map_key);
  REQUIRE(hits[1].location.path.size() == 3);
  CHECK(std::get<identity_step>(hits[1].location.path[0]).identity == b);
  CHECK(read_path(input, hits[1].location.path).value() == caors::value{a});
  CHECK_FALSE(restored.scan_references(input, {.max_nodes = 4}));
  CHECK_FALSE(restored.scan_references(input, {.max_depth = 3}));
  auto bad = restored.scan_references(wrap(caors::value{false}));
  REQUIRE_FALSE(bad);
  CHECK(bad.error().path.size() == 3);
  auto opaque = data_schema::build(std::array<schema_node, 1>{schema_opaque{false}}).value();
  CHECK_FALSE(opaque.scan_references(input));
}
