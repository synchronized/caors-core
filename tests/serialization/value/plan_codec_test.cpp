// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/associative/model.h"
#include "caors/meta/cap/representation/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/cap/codec/std.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_set.h"

#include <algorithm>
#include <array>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
using namespace caors::serialization;
constexpr auto sample_id = guid::literal("b69872ed-3384-4776-86e5-fd61189ad51d");

struct sample {
  explicit sample(std::int64_t number) : n(number) {}
  std::int64_t n;
};

struct encode {
  static constexpr bool nullable = false;
  static error write(writer& out, const sample& item) {
    if (auto e = out.begin_record({}, 1); e.failed())
      return e;
    if (auto e = out.field("count"); e.failed())
      return e;
    if (auto e = out.write_i64(item.n); e.failed())
      return e;
    return out.end_record();
  }
};
struct decode {
  static result<sample> construct(reader_node in) {
    auto child = in.find("count");
    auto* n = child ? child->get_if<std::int64_t>() : nullptr;
    if (!n || *n < 0)
      return caors::unexpected{error{serialization::errc::invalid_argument}};
    return sample{*n};
  }
};
struct update {
  static error restore_into(reader_node in, sample& target) {
    auto item = decode::construct(in);
    if (!item)
      return item.error();
    target.n = item->n;
    return {};
  }
};
struct full_codec : encode, decode, update {};

template <typename Codec> auto registry_with_codec() {
  meta::registry_builder builder;
  REQUIRE(builder.extend<sample>()
              .capability(serialization::cap::codec::of<sample, Codec>())
              .commit()
              .ok());
  REQUIRE(builder.type<sample>(caors::stable_type_id{sample_id}).commit().ok());
  return builder.build().value();
}

TEST_CASE("重复 Codec 诊断指向同一注册代的两份扩展", "[serialization][codec]") {
  using contract = serialization::cap::codec;
  meta::registry_builder builder;
  REQUIRE(builder.extend<sample>().capability(contract::of<sample, full_codec>()).commit().ok());
  REQUIRE(builder.type<sample>(caors::stable_type_id{sample_id}).commit().ok());
  REQUIRE(builder.extend<sample>().capability(contract::of<sample, encode>()).commit().ok());
  auto result = builder.build();
  REQUIRE_FALSE(result);
  CHECK(result.error().cause == meta::registration_errc::duplicate_component);
  CHECK(result.error().target == type_id_of<sample>());
  CHECK(result.error().capability == meta::cap::contract_id<contract>());
  CHECK(result.error().extension == 1);
  CHECK(result.error().previous_extension == 0);
}

TEST_CASE("标准 Codec 保留路径和时间的普通存档形状", "[serialization][codec]") {
  using path = std::filesystem::path;
  using duration = std::chrono::seconds;
  using instant = caors::system_clock::time_point;
  using codec = serialization::cap::codec;
  meta::registry_builder types;
  REQUIRE(types.type<path>(caors::stable_type_id::literal("a0d04c14-666e-4070-bc92-953cac4ba9c6"))
              .capability(codec::of<path>())
              .commit()
              .ok());
  REQUIRE(
      types.type<duration>(caors::stable_type_id::literal("71400b94-a3a7-490f-87b8-a276686b107a"))
          .capability(codec::of<duration>())
          .commit()
          .ok());
  REQUIRE(
      types.type<instant>(caors::stable_type_id::literal("afd6dd8b-4782-4f74-9ba0-61c589e5d7f0"))
          .capability(codec::of<instant>())
          .commit()
          .ok());
  auto registry = types.build().value();
  auto path_type = registry.resolve<path>();
  auto duration_type = registry.resolve<duration>();
  auto time_type = registry.resolve<instant>();
  plan_set_builder builder{registry};
  auto operations =
      plan_operation::capture | plan_operation::restore_into | plan_operation::construct;
  for (const auto& type : {path_type, duration_type, time_type})
    REQUIRE(builder.add_root(type, operations).ok());
  auto plans = builder.build().value();
  auto path_plan = plans.find(path_type).value();
  path name{u8"地图/角色"};
  auto host = meta::make_any_ref(path_type, name);
  auto path_scan = path_plan.scan_references(path_plan.capture(host.as_const()).value());
  REQUIRE(path_scan);
  CHECK(path_scan->empty());
  CHECK_FALSE(path_plan.scan_references(caors::value{false}));
  CHECK(json::encode(path_plan, host.as_const()).value() == R"("地图/角色")");
  auto wire = messagepack::encode(path_plan, host.as_const()).value();
  name.clear();
  REQUIRE(messagepack::restore_into(path_plan, host, wire.view()));
  CHECK(name == path{u8"地图/角色"});
  const char invalid_byte = static_cast<char>(0xff);
  CHECK_FALSE(caors::value::text(std::string_view{&invalid_byte, 1}));
  const std::string malformed = std::string{"\""} + invalid_byte + '"';
  CHECK_FALSE(json::restore_into(path_plan, host, malformed));
  const caors::value wrong_kind{42};
  CHECK_FALSE(path_plan.restore_into(host, wrong_kind));
  auto path_view = path_type.capability<codec>().bind<meta::cap::access::read_write>(host);
  REQUIRE(path_view);
  CHECK(path_view->restore_into(reader_node{wrong_kind}) ==
        error{serialization::errc::invalid_argument});
  CHECK(name == path{u8"地图/角色"});
  auto duration_plan = plans.find(duration_type).value();
  auto built = duration_plan.construct(caors::value{std::int64_t{-7}});
  REQUIRE(built);
  REQUIRE(built->try_cast<const duration>());
  CHECK(*built->try_cast<const duration>() == duration{-7});
  auto time_plan = plans.find(time_type).value();
  instant time{std::chrono::duration_cast<instant::duration>(std::chrono::microseconds{-1999})};
  auto current = meta::make_any_ref(time_type, time);
  CHECK(json::encode(time_plan, current.as_const()).value() == "-1");
  REQUIRE(json::restore_into(time_plan, current, "14"));
  CHECK(time == instant{std::chrono::milliseconds{14}});
  if constexpr (std::ratio_less_v<instant::duration::period, std::milli>) {
    CHECK_FALSE(
        time_plan.restore_into(current, caors::value{std::numeric_limits<std::int64_t>::max()}));
    CHECK(time == instant{std::chrono::milliseconds{14}});
  }
}

struct described_codec : full_codec {
  static data_schema schema() {
    return data_schema::build(std::array<schema_node, 2>{schema_record{{}, 0, {{"count", 1, true}}},
                                                         caors::value_kind::int64})
        .value();
  }
};

TEST_CASE("声明数据契约的 Codec 在普通格式使用逻辑字段", "[serialization][codec]") {
  auto registry = registry_with_codec<described_codec>();
  auto type = registry.resolve<sample>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  auto frozen = builder.build().value();
  auto plan = frozen.find(type).value();
  sample target{12};
  auto ref = meta::make_any_ref(type, target);
  CHECK(json::encode(plan, ref.as_const()).value() == R"({"count":12})");
  value_writer output;
  REQUIRE(plan.write(output.events(), ref.as_const()));
  auto logical = output.finish();
  REQUIRE(logical);
  auto scan = plan.scan_references(*logical);
  REQUIRE_FALSE(scan);
  CHECK(scan.error().cause == serialization::errc::unsupported);
  CHECK_FALSE(output.finish());
  CHECK(output.events().write_null().failed());
  REQUIRE(plan.restore_into(ref, serialization::reader_node{*logical}));
  auto wire = messagepack::encode(plan, ref.as_const()).value();
  target.n = 0;
  REQUIRE(messagepack::restore_into(plan, ref, wire.view()));
  CHECK(target.n == 12);
  CHECK_FALSE(json::restore_into(plan, ref, R"({"unsupported":9})"));
  CHECK(target.n == 12);
  REQUIRE(json::restore_into(plan, ref, R"({"count":9,"extra":[[[5]]]})",
                             {.ignore_unknown_fields = true}));
  CHECK(target.n == 9);
  CHECK_FALSE(json::restore_into(plan, ref, R"({"count":12,"extra":[[[5]]]})",
                                 {.max_depth = 3, .ignore_unknown_fields = true}));
  CHECK(target.n == 9);
  auto missing = plan.restore_into(ref, caors::value::record({}, {}).value());
  REQUIRE_FALSE(missing);
  CHECK(missing.error().cause == serialization::errc::not_found);
  CHECK(missing.error().path == caors::vector<caors::string>{"count"});
  CHECK(target.n == 9);
}
TEST_CASE("普通格式读取 Codec 契约失败时保留路径与偏移", "[serialization][codec]") {
  struct samples_codec : full_codec {
    static data_schema schema() {
      return data_schema::build(std::array<schema_node, 4>{
                                    schema_record{{}, 0, {{"samples", 1, true}}},
                                    schema_sequence{2}, schema_record{{}, 0, {{"count", 3, true}}},
                                    caors::value_kind::int64})
          .value();
    }
  };
  auto registry = registry_with_codec<samples_codec>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<sample>(plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto type = registry.resolve<sample>();
  auto plan = plans.find(type).value();
  sample target{37};
  auto host = meta::make_any_ref(type, target);
  std::string_view json_text;
  std::size_t json_offset{}, packed_offset{};
  const caors::vector<caors::string> path{"samples", "1", "count"};
  // 第一项完整；第二项在不同的读取阶段失败。
  constexpr std::string_view prefix = "\x81\xa7"
                                      "samples"
                                      "\x92\x81\xa5"
                                      "count"
                                      "\x04";
  std::string wire{prefix};
  SECTION("缺少第二项的必填字段，偏移指向该记录") {
    json_text = R"({"samples":[{"count":4},{}]})";
    json_offset = json_text.rfind('{');
    packed_offset = wire.size();
    wire += "\x80";
  }
  SECTION("嵌套字段的值类型错误") {
    json_text = R"({"samples":[{"count":4},{"count":"bad"}]})";
    json_offset = json_text.find(R"("bad")");
    wire += "\x81\xa5"
            "count";
    packed_offset = wire.size();
    wire += "\xa3"
            "bad";
  }
  SECTION("嵌套字段的字符串 token 被截断") {
    json_text = R"({"samples":[{"count":4},{"co\u0075nt":"b)";
    json_offset = json_text.rfind('"');
    wire += "\x81\xa5"
            "count";
    packed_offset = wire.size();
    wire += "\xa3"
            "b";
  }
  auto from_json = json::restore_into(plan, host, json_text);
  REQUIRE_FALSE(from_json);
  CHECK(from_json.error().path == path);
  CHECK(from_json.error().offset == json_offset);
  CHECK(target.n == 37);
  auto from_msgpack = messagepack::restore_into(plan, host, std::as_bytes(std::span{wire}));
  REQUIRE_FALSE(from_msgpack);
  CHECK(from_msgpack.error().path == path);
  CHECK(from_msgpack.error().offset == packed_offset);
  CHECK(target.n == 37);
}

TEST_CASE("显式 Codec 经冻结计划采集、独立构造、原位恢复并往返自描述 JSON",
          "[serialization][codec]") {
  auto registry = registry_with_codec<full_codec>();
  auto type = registry.resolve<sample>();
  const auto codec = type.capability<serialization::cap::codec>();
  REQUIRE(codec);
  sample host{25};
  auto readonly = meta::make_any_ref(type, std::as_const(host));
  REQUIRE(codec.bind(readonly));
  static_assert(!std::convertible_to<decltype(readonly), meta::any_ref>);
  auto foreign = registry_with_codec<full_codec>();
  CHECK_FALSE(codec.bind(meta::make_any_ref(foreign.resolve<sample>(), host)));
  CHECK(codec.can_write());
  CHECK(codec.can_construct());
  CHECK(codec.can_restore_into());
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(type, plan_operation::capture | plan_operation::construct |
                                  plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  sample item{47};
  auto ref = meta::make_any_ref(type, item);
  auto captured = root.capture(ref);
  REQUIRE(captured);
  auto json = json::encode(*captured);
  REQUIRE(json);
  auto input = json::decode(*json);
  REQUIRE(input);
  auto owned = root.construct(*input);
  REQUIRE(owned);
  REQUIRE(owned->try_cast<const sample>());
  CHECK(owned->try_cast<const sample>()->n == 47);
  item.n = 11;
  SECTION("原位恢复") {
    REQUIRE(root.restore_into(ref, *input));
    CHECK(item.n == 47);
  }
  SECTION("输出和输入共享节点及深度限制") {
    execution_options bounds{};
    bounds.max_nodes = 1;
    CHECK_FALSE(root.capture(ref, bounds));
    CHECK_FALSE(root.restore_into(ref, *input, bounds));
    bounds.max_nodes = 2;
    bounds.max_depth = 1;
    CHECK_FALSE(root.capture(ref, bounds));
    CHECK_FALSE(root.construct(*input, bounds));
    CHECK(item.n == 11);
  }
  SECTION("拒绝不匹配的逻辑数据并保留原生错误") {
    auto status = root.restore_into(ref, caors::value{false});
    REQUIRE_FALSE(status);
    CHECK(status.error().cause == serialization::errc::invalid_argument);
    CHECK(item.n == 11);
    CHECK_FALSE(root.construct(caors::value{}));
  }
}

TEST_CASE("Codec 三个方向分别授权且不会回退到其他策略", "[serialization][codec]") {
  auto check = []<typename C>(plan_operation good, plan_operation missing) {
    auto registry = registry_with_codec<C>();
    plan_set_builder builder{registry};
    REQUIRE(builder.add_root<sample>(good).ok());
    REQUIRE(builder.build());
    REQUIRE(builder.add_root<sample>(missing).ok());
    auto built = builder.build();
    REQUIRE_FALSE(built);
    CHECK(built.error().cause == serialization::errc::unsupported);
  };
  check.template operator()<encode>(plan_operation::capture, plan_operation::construct);
  check.template operator()<decode>(plan_operation::construct | plan_operation::replace,
                                    plan_operation::restore_into);
  check.template operator()<update>(plan_operation::restore_into, plan_operation::capture);
}

TEST_CASE("只提供构造的 Codec 可向记录 setter 安装候选，失败时附带字段路径",
          "[serialization][codec]") {
  struct envelope {
    sample inner{0};
    unsigned writes = 0;
    sample get() const { return inner; }
    void set(sample next) {
      inner = next;
      ++writes;
    }
  };
  constexpr auto outer_id = guid::literal("ef0af648-fc94-4b70-ae59-e3811f6cfdee");
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(serialization::cap::codec::of<sample, decode>())
              .commit()
              .ok());
  REQUIRE(types.type<envelope>(caors::stable_type_id{outer_id})
              .metadata(record{})
              .property<&envelope::get, &envelope::set>("inner")(field{})
              .commit()
              .ok());
  auto registry = types.build().value();
  auto type = registry.resolve<envelope>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::restore_into).ok());
  auto compiled = plans.build().value();
  auto root = compiled.find(type).value();
  envelope object;
  auto target = meta::make_any_ref(type, object);
  caors::record_field count{"count", caors::value{11}};
  caors::record_field inner{"inner", caors::value::record({}, std::span{&count, 1U}).value()};
  REQUIRE(root.restore_into(target, caors::value::record(outer_id, std::span{&inner, 1U}).value()));
  CHECK(object.inner.n == 11);
  inner.content = caors::value{};
  auto status =
      root.restore_into(target, caors::value::record(outer_id, std::span{&inner, 1U}).value());
  REQUIRE_FALSE(status);
  REQUIRE(status.error().path.size() == 1);
  CHECK(status.error().path.front() == "inner");
  CHECK(object.writes == 1);
}

struct tagged_map {
  static constexpr bool nullable = false;
  static error write(writer& out, const sample& item) {
    if (auto e = out.begin_tagged(caors::global_tag{sample_id}); e.failed())
      return e;
    if (auto e = out.begin_map(1); e.failed())
      return e;
    if (auto e = out.key(caors::value{7U}); e.failed())
      return e;
    if (auto e = out.begin_sequence(caors::sequence_mode::identified, 1); e.failed())
      return e;
    if (auto e = out.element_identity(sample_id); e.failed())
      return e;
    if (auto e = out.write_i64(item.n); e.failed())
      return e;
    if (auto e = out.end_sequence(); e.failed())
      return e;
    if (auto e = out.end_map(); e.failed())
      return e;
    return out.end_tagged();
  }
};

TEST_CASE("Codec 的嵌套容器保留标签、键和元素身份并计入共享预算", "[serialization][codec]") {
  auto registry = registry_with_codec<tagged_map>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<sample>().ok());
  auto plans = builder.build().value();
  const auto type = registry.resolve<sample>();
  auto root = plans.find(type).value();
  sample source{7};
  auto ref = meta::make_any_ref(type, source);
  execution_options limits{};
  limits.max_nodes = 5;
  limits.max_depth = 4;
  auto value = root.capture(ref, limits);
  REQUIRE(value);
  reader_node tagged{*value};
  REQUIRE(tagged.tag());
  CHECK(*tagged.tag() == caors::value_tag{caors::global_tag{sample_id}});
  auto map = tagged.content();
  REQUIRE(map);
  auto key = map->key_at(0);
  REQUIRE(key);
  REQUIRE(key->get_if<std::uint64_t>());
  CHECK(*key->get_if<std::uint64_t>() == 7);
  auto seq = map->at(0);
  REQUIRE(seq);
  CHECK(seq->identity_at(0) == sample_id);
  auto item = seq->at(0);
  REQUIRE(item);
  REQUIRE(item->get_if<std::int64_t>());
  CHECK(*item->get_if<std::int64_t>() == 7);
  limits.max_nodes = 4;
  CHECK_FALSE(root.capture(ref, limits));
}

struct malformed {
  static error write(writer& out, const sample& s) {
    if (s.n == 1) {
      (void)out.write_null();
      (void)out.write_null();
      return {};
    }
    if (auto e = out.begin_sequence(caors::sequence_mode::positional, 1); e.failed())
      return e;
    return {};
  }
};

TEST_CASE("Codec 错误的事件序列不能发布部分值", "[serialization][codec]") {
  auto registry = registry_with_codec<malformed>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<sample>().ok());
  auto plans = builder.build().value();
  auto type = registry.resolve<sample>();
  auto root = plans.find(type).value();
  for (const int n : {0, 1}) {
    sample value{n};
    auto out = root.capture(meta::make_any_ref(type, value));
    REQUIRE_FALSE(out);
    CHECK(out.error().cause == serialization::errc::invalid_argument);
  }
}

TEST_CASE("冻结计划拒绝错误的 Codec 宿主与冲突的显式策略", "[serialization][codec]") {
  meta::registry_builder builder;
  struct other {};
  SECTION("错误宿主") {
    REQUIRE(builder.type<other>(caors::stable_type_id{sample_id})
                .capability(serialization::cap::codec::of<sample, full_codec>())
                .commit()
                .ok());
  }
  SECTION("同一宿主选择两种策略") {
    REQUIRE(builder.type<sample>(caors::stable_type_id{sample_id})
                .metadata(record{})
                .metadata(use_capability<serialization::cap::codec>{})
                .capability(serialization::cap::codec::of<sample, full_codec>())
                .commit()
                .ok());
  }
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root(registry.resolve(caors::type_id_of<other>()) ? registry.resolve<other>()
                                                                     : registry.resolve<sample>())
              .ok());
  CHECK_FALSE(plans.build());
}

// 同一原生数组既有顺序视图，也可按第一个数作键、第二个数作值。
using pair_array = std::array<int, 2>;
struct single_mapping {
  using value_type = pair_array;
  using key_type = int;
  using mapped_type = int;
  static constexpr bool enabled = true, owns_elements = true, complete_coverage = true;
  static std::size_t size(const pair_array&) { return 1; }
  static bool contains(const pair_array& v, int k) { return v[0] == k; }
  static const int* find(const pair_array& v, int k) { return contains(v, k) ? &v[1] : nullptr; }
  template <typename F> static bool visit(const pair_array& v, F f) { return f(v[0], v[1]); }
  static const meta::cap::detail::keyed_bulk_ops*
  bulk_operations(std::type_identity<single_mapping>) {
    static const meta::cap::detail::keyed_bulk_ops bulk{
        [](const void*, std::span<void* const> keys, caors::memory_resource*) {
          return keys.size();
        },
        [](void* target, std::span<void* const> keys, std::span<void* const> mapped) {
          if (keys.size() != 1 || mapped.size() != 1)
            return false;
          *static_cast<pair_array*>(target) = {*static_cast<int*>(keys[0]),
                                               *static_cast<int*>(mapped[0])};
          return true;
        }};
    return &bulk;
  }
};
TEST_CASE("同一数组的序列和自定义映射绑定分别安装自己的候选", "[serialization][capability]") {
  namespace mc = meta::cap;
  meta::registry_builder types;
  auto native = types.type<pair_array>(caors::stable_type_id{sample_id});
  auto mapping = mc::model<mc::associative, single_mapping>::make();
  native.capability(mapping);
  caors::value input;
  SECTION("按映射写入唯一键值对") {
    native.metadata(use_capability<mc::associative>{});
    input =
        caors::value::map(std::array{caors::map_entry{caors::value{5}, caors::value{9}}}).value();
  }
  SECTION("按位置顺序写入两个元素") {
    native.metadata(use_capability<mc::sequence>{});
    input = caors::value::sequence(caors::sequence_mode::positional,
                                   std::array{caors::sequence_element{{}, caors::value{5}},
                                              caors::sequence_element{{}, caors::value{9}}})
                .value();
  }
  REQUIRE(native.commit().ok());
  auto registry = types.build().value();
  auto type = registry.resolve<pair_array>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  auto plans = builder.build();
  REQUIRE(plans);
  auto root = plans->find(type).value();
  pair_array values{};
  auto ref = meta::make_any_ref(type, values);
  REQUIRE(root.restore_into(ref, input));
  CHECK(values == pair_array{5, 9});
  CHECK(root.capture(ref).value() == input);
}

struct sum_codec {
  static error write(writer& out, const pair_array& value) {
    return out.write_i64(static_cast<std::int64_t>(value[0]) + value[1]);
  }
};
struct array_expression {
  using value_type = pair_array;
  using representation_type = int;
  static constexpr bool enabled = true;
  static int to_representation(const pair_array& value) { return value[0]; }
};
TEST_CASE("同一类型按显式策略、注册代 Codec 或唯一默认能力选择持久化形状",
          "[serialization][codec]") {
  namespace mc = meta::cap;
  using codec = serialization::cap::codec;
  meta::registry_builder types;
  auto native = types.type<pair_array>(caors::stable_type_id{sample_id});
  native.capability(mc::model<mc::associative, single_mapping>::make());
  native.capability(mc::model<mc::representation, array_expression>::make());
  caors::value_kind expected = caors::value_kind::null;
  std::int64_t expected_number = 10;
  caors::vector<caors::string> conflicts;
  auto op = plan_operation::capture;
  SECTION("两种默认能力必须点名") { conflicts = {"associative", "sequence"}; }
  SECTION("专门登记的 Codec 优先于两个默认能力") {
    native.capability(codec::of<pair_array, sum_codec>());
    expected = caors::value_kind::int64;
  }
  SECTION("显式选择序列优先于 Codec") {
    native.capability(codec::of<pair_array, sum_codec>()).metadata(use_capability<mc::sequence>{});
    expected = caors::value_kind::sequence;
  }
  SECTION("显式选择原生表达优先于 Codec 和容器绑定") {
    native.capability(codec::of<pair_array, sum_codec>())
        .metadata(use_capability<mc::representation>{});
    expected = caors::value_kind::int64;
    expected_number = 3;
  }
  SECTION("显式选择关联容器") {
    native.metadata(use_capability<mc::associative>{});
    expected = caors::value_kind::map;
  }
  SECTION("显式 Record 授权支持具有固有序列能力的类型") {
    native.metadata(record{record_policy::all});
    expected = caors::value_kind::record;
  }
  SECTION("两个显式选择冲突") {
    native.metadata(use_capability<mc::sequence>{}).metadata(use_capability<mc::associative>{});
    conflicts = {"associative", "sequence"};
  }
  SECTION("显式选择缺失的 Codec") {
    native.metadata(use_capability<codec>{});
    conflicts = {"codec"};
  }
  SECTION("默认 Codec 缺少恢复操作也不回退到数组") {
    native.capability(codec::of<pair_array, sum_codec>());
    op = plan_operation::restore_into;
  }
  REQUIRE(native.commit().ok());
  auto registry = types.build().value();
  auto type = registry.resolve<pair_array>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, op).ok());
  auto compiled = plans.build();
  if (!conflicts.empty()) {
    REQUIRE_FALSE(compiled);
    CHECK(std::ranges::is_permutation(compiled.error().candidates, conflicts));
    return;
  }
  if (op == plan_operation::restore_into) {
    REQUIRE_FALSE(compiled);
    CHECK(compiled.error().cause == serialization::errc::unsupported);
    return;
  }
  REQUIRE(compiled);
  pair_array input{3, 7};
  auto value = compiled->find(type).value().capture(meta::make_any_ref(type, input));
  REQUIRE(value);
  REQUIRE(value->kind() == expected);
  if (expected == caors::value_kind::int64)
    CHECK(*value->get_if<std::int64_t>() == expected_number);
}

TEST_CASE("子类型策略歧义保留字段路径并限定在登记它的注册代", "[serialization][codec]") {
  namespace mc = meta::cap;
  struct holder {
    pair_array items;
  };
  meta::registry_builder types;
  REQUIRE(types.type<pair_array>(caors::stable_type_id{sample_id})
              .capability(mc::model<mc::associative, single_mapping>::make())
              .commit()
              .ok());
  REQUIRE(types.type<holder>(caors::stable_type_id::literal("eec99fbe-b7e7-4f81-9710-96b77aed9114"))
              .metadata(record{record_policy::all})
              .property<&holder::items>("items")
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root<holder>().ok());
  auto result = plans.build();
  REQUIRE_FALSE(result);
  REQUIRE(result.error().path.size() == 1);
  CHECK(result.error().path.front() == "items");
  CHECK(result.error().phase == caors::serialization::plan_phase::build);
  CHECK(result.error().native_type == caors::type_id_of<pair_array>());
  CHECK(result.error().stable_id.value() == sample_id);
  CHECK(result.error().candidates.size() == 2);

  auto other = meta::registry_builder{}.build().value();
  plan_set_builder defaults{other};
  REQUIRE(defaults.add_root<pair_array>().ok());
  auto compiled = defaults.build().value();
  pair_array values{1, 2};
  auto type = other.resolve<pair_array>();
  auto captured = compiled.find(type).value().capture(meta::make_any_ref(type, values));
  REQUIRE(captured);
  CHECK(captured->kind() == caors::value_kind::sequence);
}

TEST_CASE("显式记录优先于为同一类型登记的 Codec", "[serialization][codec]") {
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(serialization::cap::codec::of<sample, full_codec>())
              .metadata(record{record_policy::all})
              .property<&sample::n>("native_count")
              .commit()
              .ok());
  auto registry = types.build().value();
  auto type = registry.resolve<sample>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type).ok());
  auto compiled = plans.build().value();
  sample input{5};
  auto value = compiled.find(type).value().capture(meta::make_any_ref(type, input)).value();
  CHECK(reader_node{value}.find("native_count").has_value());
}
struct envelope_sample {
  sample payload;
};

struct parameter {
  meta::any value;
};

struct parameter_codec {
  static constexpr bool nullable = false;
  static data_schema schema() {
    return data_schema::build(std::array<schema_node, 3>{
                                  schema_record{{}, 0, {{"type", 1, true}, {"value", 2, true}}},
                                  caors::value_kind::guid, caors::value_kind::int64})
        .value();
  }
  static error write(writer& out, const parameter& p, codec_write_context& ctx) {
    if (auto e = out.begin_record({}, 2); e.failed())
      return e;
    if (auto e = out.field("type"); e.failed())
      return e;
    if (auto e = out.write_guid(p.value.get_type().stable_id().value()); e.failed())
      return e;
    if (auto e = ctx.write_dynamic_field("value", p.value.borrow()); e.failed())
      return e;
    return out.end_record();
  }
  static error restore_into(reader_node input, parameter& p, codec_read_context& ctx) {
    auto kind = input.find("type");
    auto id = kind ? kind->get_if<guid>() : nullptr;
    if (!id)
      return serialization::errc::invalid_type;
    auto value = ctx.construct_dynamic_field("value", *id);
    if (!value)
      return value.error();
    p.value = std::move(*value);
    return {};
  }
};

TEST_CASE("Codec 按存档中的稳定 GUID 在冻结候选中恢复实际类型", "[serialization][codec]") {
  using codec = serialization::cap::codec;
  using namespace std::chrono;
  constexpr auto seconds_id = guid::literal("01d2434f-1802-4ab6-a4b6-097e2edb268d");
  constexpr auto millis_id = guid::literal("155884ae-61d8-4c38-ae74-b0488c7f8ace");
  constexpr auto minutes_id = guid::literal("38a2fcd7-d65d-4aa8-b7c5-7b91c537fa29");
  auto make_registry = [&] {
    meta::registry_builder types;
    REQUIRE(types.type<seconds>(caors::stable_type_id{seconds_id})
                .capability(codec::of<seconds>())
                .commit()
                .ok());
    REQUIRE(types.type<milliseconds>(caors::stable_type_id{millis_id})
                .capability(codec::of<milliseconds>())
                .commit()
                .ok());
    REQUIRE(types.type<minutes>(caors::stable_type_id{minutes_id})
                .capability(codec::of<minutes>())
                .commit()
                .ok());
    REQUIRE(
        types
            .type<parameter>(caors::stable_type_id::literal("cc238299-876f-4f1b-a80a-8458062bfaed"))
            .capability(codec::of<parameter, parameter_codec, seconds, milliseconds>())
            .commit()
            .ok());
    return types.build().value();
  };
  auto registry = make_registry();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<parameter>(plan_operation::capture | plan_operation::restore_into).ok());
  REQUIRE(builder.add_root<minutes>().ok());
  auto plans = builder.build().value();
  auto type = registry.resolve<parameter>();
  auto plan = plans.find(type).value();
  parameter restored;
  auto roundtrip = [&]<typename T>(T n) {
    parameter source{meta::any::copy_from_raw(registry.resolve<T>(), &n)};
    auto text = json::encode(plan, source);
    auto bytes = messagepack::encode(plan, source);
    REQUIRE(text);
    REQUIRE(bytes);
    REQUIRE(json::restore_into(plan, restored, *text));
    REQUIRE(restored.value.try_cast<const T>());
    CHECK(*restored.value.try_cast<const T>() == n);
    restored = {};
    REQUIRE(messagepack::restore_into(plan, restored, bytes->view()));
    REQUIRE(restored.value.try_cast<const T>());
    CHECK(*restored.value.try_cast<const T>() == n);
  };
  roundtrip(seconds{7});
  roundtrip(milliseconds{7});
  auto valid = plan.capture(meta::make_any_ref(type, restored)).value();
  auto budget = plan.restore_into(meta::make_any_ref(type, restored), valid, {.max_nodes = 3});
  REQUIRE(budget);
  CHECK_FALSE(plan.restore_into(meta::make_any_ref(type, restored), valid, {.max_nodes = 2}));
  for (auto id : {minutes_id, guid{}}) {
    auto value = caors::replace_path(valid, caors::value_path{caors::property_step{"type"}},
                                     caors::value{id})
                     .value();
    auto rejected = plan.restore_into(meta::make_any_ref(type, restored), value);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().path == caors::vector<caors::string>{"value"});
    CHECK(rejected.error().cause ==
          (id ? serialization::errc::unsupported : serialization::errc::invalid_type));
    REQUIRE(restored.value.try_cast<const milliseconds>());
    CHECK(*restored.value.try_cast<const milliseconds>() == milliseconds{7});
  }
  auto other = make_registry();
  auto foreign = meta::make_any(other.resolve<seconds>());
  auto undeclared = meta::make_any(registry.resolve<minutes>());
  for (auto* candidate : {&foreign, &undeclared}) {
    parameter source{std::move(*candidate)};
    auto rejected = plan.capture(meta::make_any_ref(type, source));
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().path == caors::vector<caors::string>{"value"});
    CHECK(rejected.error().cause == (candidate == &foreign ? serialization::errc::invalid_type
                                                           : serialization::errc::unsupported));
  }
}

struct envelope_codec {
  static constexpr bool nullable = false;
  static data_schema schema() {
    return data_schema::build(
               std::array<schema_node, 3>{schema_record{{}, 0, {{"payload", 1, true}}},
                                          schema_record{{}, 0, {{"count", 2, true}}},
                                          caors::value_kind::int64})
        .value();
  }
  static error write(writer& out, const envelope_sample& v, codec_write_context& ctx) {
    if (auto e = out.begin_record({}, 1); e.failed())
      return e;
    if (auto e = ctx.write_field("payload", v.payload); e.failed())
      return e;
    return out.end_record();
  }
  static result<envelope_sample> construct(reader_node, caors::memory_resource*,
                                           codec_read_context& ctx) {
    auto child = ctx.construct_field<sample>("payload");
    if (!child)
      return caors::unexpected{child.error()};
    return envelope_sample{*child->try_cast<const sample>()};
  }
  static error restore_into(reader_node in, envelope_sample& target, codec_read_context& ctx) {
    auto value = construct(in, nullptr, ctx);
    if (!value)
      return value.error();
    target = std::move(*value);
    return {};
  }
};

TEST_CASE("Codec 的具名字段由同代子计划读写并保留诊断", "[serialization][codec]") {
  using codec = serialization::cap::codec;
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(codec::of<sample, full_codec>())
              .commit()
              .ok());
  const auto parent_id = guid::literal("499426ff-b9e3-4444-a4bb-e5120113ef97");
  auto binding = codec::of<envelope_sample, envelope_codec, sample>();
  bool declared = true;
  SECTION("冻结时声明子类型") {}
  SECTION("运行时拒绝未声明的字段类型") {
    binding = codec::of<envelope_sample, envelope_codec>();
    declared = false;
  }
  REQUIRE(types.type<envelope_sample>(caors::stable_type_id{parent_id})
              .capability(std::move(binding))
              .commit()
              .ok());
  auto registry = types.build().value();
  auto type = registry.resolve<envelope_sample>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(type, plan_operation::capture | plan_operation::restore_into |
                                  plan_operation::construct)
              .ok());
  auto plans = builder.build().value();
  REQUIRE_FALSE(plans.find(registry.resolve<sample>()));
  auto compiled = plans.find(type).value();
  envelope_sample source{sample{17}};
  auto host = meta::make_any_ref(type, source);
  auto captured = compiled.capture(host.as_const(), {.max_depth = 3, .max_nodes = 3});
  if (!declared) {
    REQUIRE_FALSE(captured);
    CHECK(captured.error().cause == serialization::errc::unsupported);
    CHECK(captured.error().path == caors::vector<caors::string>{"payload"});
    auto valid =
        json::decode(compiled.export_schema().value(), R"({"payload":{"count":4}})").value();
    auto denied = compiled.restore_into(host, valid);
    REQUIRE_FALSE(denied);
    CHECK(denied.error().cause == serialization::errc::unsupported);
    CHECK(denied.error().path == caors::vector<caors::string>{"payload"});
    CHECK(source.payload.n == 17);
    return;
  }
  REQUIRE(captured);
  auto built = compiled.construct(*captured, {.max_depth = 3, .max_nodes = 3});
  REQUIRE(built);
  CHECK(built->try_cast<const envelope_sample>()->payload.n == 17);
  source.payload.n = 0;
  REQUIRE(compiled.restore_into(host, *captured));
  CHECK(source.payload.n == 17);
  CHECK_FALSE(compiled.capture(host.as_const(), {.max_depth = 2}));
  CHECK_FALSE(compiled.capture(host.as_const(), {.max_nodes = 2}));
  auto json_text = json::encode(compiled, host.as_const());
  REQUIRE(json_text);
  CHECK(*json_text == R"({"payload":{"count":17}})");
  auto packed = messagepack::encode(compiled, host.as_const());
  REQUIRE(packed);
  source.payload.n = 0;
  REQUIRE(json::restore_into(compiled, host, *json_text));
  CHECK(source.payload.n == 17);
  source.payload.n = 0;
  REQUIRE(messagepack::restore_into(compiled, host, packed->view()));
  CHECK(source.payload.n == 17);
  auto invalid = json::parse(R"({"payload":{"count":-1}})").value();
  auto bad = compiled.restore_into(host, invalid);
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == serialization::errc::invalid_argument);
  CHECK(bad.error().path == caors::vector<caors::string>{"payload"});
  CHECK(source.payload.n == 17);
}

TEST_CASE("嵌套 Codec 读写均保留契约内的分支、映射和序列位置", "[serialization][codec]") {
  struct child_codec : tagged_map, decode {
    static data_schema schema() {
      return data_schema::build(
                 std::array<schema_node, 5>{schema_tagged{{{caors::global_tag{sample_id}, 1}}},
                                            schema_map{2, 3}, caors::value_kind::uint64,
                                            schema_sequence{4, caors::sequence_mode::identified},
                                            caors::value_kind::string})
          .value();
    }
  };
  struct parent_codec : envelope_codec {
    static data_schema schema() {
      return data_schema::build(std::array<schema_node, 1>{schema_opaque{false}}).value();
    }
  };
  using codec = serialization::cap::codec;
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(codec::of<sample, child_codec>())
              .commit()
              .ok());
  REQUIRE(types
              .type<envelope_sample>(
                  caors::stable_type_id::literal("499426ff-b9e3-4444-a4bb-e5120113ef97"))
              .capability(codec::of<envelope_sample, parent_codec, sample>())
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<envelope_sample>(plan_operation::capture | plan_operation::restore_into)
              .ok());
  auto plans = builder.build();
  REQUIRE(plans);
  auto type = registry.resolve<envelope_sample>();
  auto plan = plans->find(type).value();
  envelope_sample source{sample{17}};
  auto host = meta::make_any_ref(type, source);
  const caors::vector<caors::string> path{"payload", "$value", "0", "value", "0"};
  auto written = plan.capture(host.as_const());
  REQUIRE_FALSE(written);
  CHECK(written.error().cause == serialization::errc::invalid_type);
  CHECK(written.error().path == path);
  CHECK(written.error().phase == plan_phase::capture);

  value_writer out;
  REQUIRE(tagged_map::write(out.events(), source.payload).ok());
  caors::record_field field{"payload", out.finish().value()};
  auto restored = plan.restore_into(host, caors::value::record({}, std::span{&field, 1U}).value());
  REQUIRE_FALSE(restored);
  CHECK(restored.error().cause == serialization::errc::invalid_type);
  CHECK(restored.error().path == path);
  CHECK(restored.error().phase == plan_phase::restore_into);
  CHECK(source.payload.n == 17);
}

TEST_CASE("父 Codec 在冻结时按执行方向检查子计划", "[serialization][codec]") {
  using codec = serialization::cap::codec;
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(codec::of<sample, encode>())
              .commit()
              .ok());
  REQUIRE(types
              .type<envelope_sample>(
                  caors::stable_type_id::literal("499426ff-b9e3-4444-a4bb-e5120113ef97"))
              .capability(codec::of<envelope_sample, envelope_codec, sample>())
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<envelope_sample>(plan_operation::capture).ok());
  REQUIRE(builder.build());
  REQUIRE(builder.add_root<envelope_sample>(plan_operation::restore_into).ok());
  auto rejected = builder.build();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == serialization::errc::unsupported);
}

struct repeated_decode : envelope_codec {
  static result<envelope_sample> construct(reader_node in, caors::memory_resource* resource,
                                           codec_read_context& ctx) {
    auto first = ctx.construct_field<sample>("payload");
    if (!first)
      return caors::unexpected{first.error()};
    return envelope_codec::construct(in, resource, ctx);
  }
};

TEST_CASE("多个 Codec 读取同一存档时共用委托节点额度", "[serialization][codec]") {
  using codec = serialization::cap::codec;
  using list = std::vector<envelope_sample>;
  meta::registry_builder types;
  REQUIRE(types.type<sample>(caors::stable_type_id{sample_id})
              .capability(codec::of<sample, full_codec>())
              .commit()
              .ok());
  REQUIRE(types
              .type<envelope_sample>(
                  caors::stable_type_id::literal("499426ff-b9e3-4444-a4bb-e5120113ef97"))
              .capability(codec::of<envelope_sample, repeated_decode, sample>())
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<list>(plan_operation::construct).ok());
  auto plans = builder.build().value();
  auto plan = plans.find(registry.resolve<list>()).value();
  auto input = json::decode(plan.export_schema().value(),
                            R"([{"payload":{"count":1}},{"payload":{"count":2}}])")
                   .value();
  REQUIRE(plan.construct(input, {.max_nodes = 9}));
  auto exhausted = plan.construct(input, {.max_nodes = 7});
  REQUIRE_FALSE(exhausted);
  CHECK(exhausted.error().cause == std::make_error_code(std::errc::value_too_large));
  CHECK(exhausted.error().path == caors::vector<caors::string>{"1", "payload"});
}
} // namespace
