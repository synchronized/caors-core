// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/representation.h"
#include "caors/meta/cap/representation/model.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include <array>
#include <catch2/catch_all.hpp>
#include <utility>

namespace {
using namespace caors;
using namespace caors::serialization;

template <typename Ref>
concept restore_target = requires(const plan& compiled, Ref target, const caors::value& input) {
  compiled.restore_into(target, input);
};
static_assert(restore_target<meta::any_ref> && !restore_target<meta::const_any_ref>);

struct coordinates {
  int x = 11;
  int y = 22;
};
struct saved_player {
  inline static int alive = 0;
  std::int8_t level = 3;
  coordinates point{};
  unsigned writes = 0;
  saved_player() { ++alive; }
  saved_player(const saved_player& other)
      : level(other.level), point(other.point), writes(other.writes) {
    ++alive;
  }
  saved_player& operator=(const saved_player&) = default;
  ~saved_player() { --alive; }
  coordinates position() const { return point; }
  bool set_position(const coordinates& next) {
    ++writes;
    if (next.x < 0)
      return false;
    point = next;
    return true;
  }
};
constexpr auto player_id = guid::literal("181c02a6-a7e1-4503-ac9f-7225b47a1e10");
constexpr auto point_id = guid::literal("181c02a6-a7e1-4503-ac9f-7225b47a1e11");

caors::value data(guid id, std::initializer_list<caors::record_field> fields) {
  return caors::value::record(id, {fields.begin(), fields.size()}).value();
}

meta::registry_ref game_types() {
  meta::registry_builder types;
  REQUIRE(types.type<coordinates>(caors::stable_type_id{point_id})
              .metadata(record{record_policy::all})
              .property<&coordinates::x>("x")
              .property<&coordinates::y>("y")
              .commit()
              .ok());
  REQUIRE(types.type<saved_player>(caors::stable_type_id{player_id})
              .metadata(record{})
              .property<&saved_player::level>("level")(field{.required = true})
              .property<&saved_player::position, &saved_player::set_position>("position")(field{})
              .commit()
              .ok());
  return types.build().value();
}

struct write_only_number {
  std::int64_t value{};
};
struct write_only_number_traits {
  static constexpr bool enabled = true;
  using value_type = write_only_number;
  using canonical_type = std::int64_t;
  static bool write(value_type& dest, canonical_type value) noexcept {
    dest.value = value;
    return true;
  }
};

TEST_CASE("只写标量支持恢复并在构建采集计划时报告缺少读操作", "[serialization]") {
  using scalar = meta::cap::scalar;
  meta::registry_builder builder;
  REQUIRE(builder.type<write_only_number>(caors::stable_type_id{point_id})
              .capability<scalar>(meta::cap::model<scalar, write_only_number_traits>::make())
              .commit()
              .ok());
  const auto registry = builder.build().value();
  auto type = registry.resolve<write_only_number>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::restore_into).ok());
  auto compiled = plans.build();
  REQUIRE(compiled);
  write_only_number target{};
  REQUIRE(compiled->find(type).value().restore_into(meta::make_any_ref(type, target),
                                                    caors::value{std::int64_t{19}}));
  CHECK(target.value == 19);
  REQUIRE(plans.add_root(type, plan_operation::capture).ok());
  CHECK_FALSE(plans.build());
}

TEST_CASE("pair 可按显式命名字段采集和恢复", "[serialization]") {
  using native = std::pair<int, int>;
  meta::registry_builder builder;
  const auto name = meta::resolve<native>().name().view();
  REQUIRE(builder.type<native>(caors::stable_type_id{point_id}, name)
              .metadata(record{record_policy::all})
              .property<&native::first>("left")
              .property<&native::second>("right")
              .commit()
              .ok());
  auto registry = builder.build().value();
  const auto type = registry.resolve<native>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  auto compiled = plans.build();
  REQUIRE(compiled);
  auto root = compiled->find(type).value();
  native input{2, 5};
  auto source = meta::make_any_ref(type, input);
  auto captured = root.capture(source);
  REQUIRE(captured);
  CHECK(*captured == data(point_id, {{"left", caors::value{2}}, {"right", caors::value{5}}}));
  native output{};
  REQUIRE(root.restore_into(meta::make_any_ref(type, output), *captured));
  CHECK(output == input);
}

TEST_CASE("只写标量字段可恢复，采集计划在构建时报告字段", "[serialization]") {
  struct sink {
    int stored = 0;
    void install(int n) { stored = n; }
  };
  meta::registry_builder builder;
  REQUIRE(builder.type<sink>(caors::stable_type_id{point_id})
              .metadata(record{record_policy::all})
              .property<nullptr, &sink::install>("x")
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<sink>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::restore_into).ok());
  auto compiled = plans.build().value();
  sink target;
  REQUIRE(compiled.find(type).value().restore_into(meta::make_any_ref(type, target),
                                                   data(point_id, {{"x", caors::value{4}}})));
  CHECK(target.stored == 4);
  REQUIRE(plans.add_root(type, plan_operation::capture).ok());
  auto capture = plans.build();
  REQUIRE_FALSE(capture);
  REQUIRE(capture.error().path.size() == 1);
  CHECK(capture.error().path.front() == "x");
}

TEST_CASE("原生构造保留初值，部分 setter 恢复保留未提供的成员", "[serialization]") {
  auto types = game_types();
  const auto type = types.resolve<saved_player>();
  plan_set_builder builder{types};
  REQUIRE(builder.add_root(type, plan_operation::construct | plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  const auto input = data(player_id, {{"level", caors::value{7}},
                                      {"position", data(point_id, {{"x", caors::value{5}}})}});
  auto native = root.construct(input);
  REQUIRE(native);
  auto* player = native->try_cast<saved_player>();
  REQUIRE(player);
  CHECK(player->level == 7);
  CHECK(player->point.y == 22);
  CHECK(player->writes == 1);
  player->point.y = 99;
  REQUIRE(root.restore_into(native->borrow(), input));
  CHECK(player->point.y == 99);
  CHECK(player->writes == 2);
  CHECK_FALSE(root.capture(native->borrow()));
}

TEST_CASE("先预检完整输入，原生 setter 拒绝时析构新构造的候选", "[serialization]") {
  auto types = game_types();
  const auto type = types.resolve<saved_player>();
  plan_set_builder builder{types};
  REQUIRE(builder.add_root(type, plan_operation::restore_into).ok());
  REQUIRE(builder.add_root(type, plan_operation::construct).ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  saved_player player;
  auto ref = meta::make_any_ref(type, player);
  auto invalid = data(player_id, {{"level", caors::value{5}},
                                  {"position", data(point_id, {{"x", caors::value{true}}})}});
  auto failed = root.restore_into(ref, invalid);
  REQUIRE_FALSE(failed);
  CHECK(failed.error().path == caors::vector<caors::string>{"position", "x"});
  CHECK(player.level == 3);
  CHECK(player.writes == 0);
  CHECK_FALSE(root.restore_into(ref, data(player_id, {{"level", caors::value{128}}})));
  CHECK_FALSE(root.restore_into(ref, data(player_id, {{"level", caors::value{2U}}})));
  CHECK_FALSE(root.restore_into(ref, data(player_id, {})));
  CHECK_FALSE(root.restore_into(ref, data(point_id, {})));
  auto extras = data(player_id, {{"level", caors::value{6}}, {"extra", caors::value{}}});
  CHECK_FALSE(root.restore_into(ref, extras));
  REQUIRE(root.restore_into(ref, extras, {.ignore_unknown_fields = true}));
  CHECK(player.level == 6);
  const auto rejected = data(player_id, {{"level", caors::value{5}},
                                         {"position", data(point_id, {{"x", caors::value{-1}}})}});
  int before = saved_player::alive;
  CHECK_FALSE(root.construct(rejected));
  CHECK(saved_player::alive == before);
}

TEST_CASE("构建时独立校验只读字段的操作资格", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<saved_player>(caors::stable_type_id{player_id})
              .metadata(record{record_policy::all})
              .property<&saved_player::position>("position")
              .commit()
              .ok());
  REQUIRE(types.type<coordinates>(caors::stable_type_id{point_id})
              .metadata(record{record_policy::all})
              .property<&coordinates::x>("x")
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<saved_player>().ok());
  REQUIRE(builder.build());
  REQUIRE(builder.add_root<saved_player>(plan_operation::restore_into).ok());
  auto failed = builder.build();
  REQUIRE_FALSE(failed);
  CHECK(failed.error().path == caors::vector<caors::string>{"position"});
}
struct external_counter {
  explicit external_counter(int initial) : value(initial) {}
  int value;
};
TEST_CASE("无默认构造的根仍可就地恢复，构造需求独立校验", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<external_counter>(caors::stable_type_id{point_id})
              .metadata(record{record_policy::all})
              .property<&external_counter::value>("value")
              .commit()
              .ok());
  auto registry = types.build().value();
  auto type = registry.resolve<external_counter>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(type, plan_operation::restore_into).ok());
  auto set = builder.build().value();
  auto root = set.find(type).value();
  external_counter counter{9};
  const auto input = data(point_id, {{"value", caors::value{15}}});
  REQUIRE(root.restore_into(meta::make_any_ref(type, counter), input));
  CHECK(counter.value == 15);
  CHECK_FALSE(root.construct(input));
  REQUIRE(builder.add_root(type, plan_operation::construct).ok());
  CHECK_FALSE(builder.build());
}

TEST_CASE("驻留名称恢复显式授权，未知输入失败后不产生驻留项", "[serialization]") {
  meta::registry_builder types;
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<caors::string_name>(plan_operation::restore_into).ok());
  auto set = builder.build().value();
  auto type = registry.resolve<caors::string_name>();
  auto root = set.find(type).value();
  caors::string_name name{};
  auto target = meta::make_any_ref(type, name);
  const auto text = guid::v4().value().string();
  const auto input = caors::value::text(text).value();
  REQUIRE_FALSE(caors::string_name::find(text));
  CHECK_FALSE(root.restore_into(target, input));
  CHECK_FALSE(caors::string_name::find(text));
  const auto used = caors::string_name::statistics();
  struct restore_limits {
    caors::name_limits limits;
    ~restore_limits() { (void)caors::string_name::set_limits(limits); }
  } reset{used.limits};
  REQUIRE(caors::string_name::set_limits({used.entries, used.text_bytes}).ok());
  auto denied = root.restore_into(target, input, {.allow_intern = true});
  REQUIRE_FALSE(denied);
  CHECK(denied.error().cause.code() == std::errc::no_buffer_space);
  CHECK(name.empty());
  CHECK_FALSE(caors::string_name::find(text));
  meta::registry_builder plugin;
  CHECK(plugin.module(text).result().code() == std::errc::no_buffer_space);
  REQUIRE(caors::string_name::set_limits(used.limits).ok());
  REQUIRE(root.restore_into(target, input, {.allow_intern = true}));
  CHECK(name.view() == text);
}
TEST_CASE("透明可空字段按一个值计费，区分 Null 和内部值", "[serialization][capability]") {
  using native = std::optional<int>;
  auto registry = meta::registry_builder{}.build().value();
  auto type = registry.resolve<native>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(type, plan_operation::capture | plan_operation::construct |
                                  plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  execution_options one;
  one.max_depth = one.max_nodes = 1;
  native target;
  auto host = meta::make_any_ref(type, target);
  CHECK(root.capture(host, one).value().kind() == caors::value_kind::null);
  REQUIRE(root.restore_into(host, caors::value{21}, one));
  CHECK(root.capture(host, one).value() == caors::value{21});
  CHECK_FALSE(root.restore_into(host, caors::value{true}, one));
  CHECK(target.value() == 21);
  REQUIRE(root.restore_into(host, caors::value{}, one));
  CHECK_FALSE(target);
  auto built = root.construct(caors::value{7}, one);
  REQUIRE(built);
  REQUIRE(built->try_cast<const native>());
  CHECK(built->try_cast<const native>()->value() == 7);
  plan_set_builder nested{registry};
  REQUIRE(nested.add_root(registry.resolve<std::optional<native>>(), plan_operation::capture).ok());
  CHECK_FALSE(nested.build());
}

TEST_CASE("分支计划按域和稳定 ID 恢复重复类型，拒绝未知标记", "[serialization][capability]") {
  using native = std::variant<int, int>;
  constexpr auto type_id = guid::literal("c3f5b000-84e2-49e4-87af-f1dc23e5e922");
  constexpr auto domain = guid::literal("6981ce45-9563-406c-8c30-2369191c033c");
  meta::registry_builder types;
  REQUIRE(types.type<native>(caors::stable_type_id{type_id})
              .metadata(variant_schema{domain, {91, 0}})
              .commit()
              .ok());
  auto registry = types.build().value();
  auto type = registry.resolve<native>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(type, plan_operation::capture | plan_operation::construct |
                                  plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  native dest(std::in_place_index<0>, 7);
  auto host = meta::make_any_ref(type, dest);
  auto encoded = [](guid domain, std::uint32_t id, int n) {
    return caors::value::tagged(caors::scoped_tag{domain, id}, caors::value{n}).value();
  };
  CHECK(root.capture(host).value() == encoded(domain, 91, 7));
  REQUIRE(root.restore_into(host, encoded(domain, 0, 42)));
  REQUIRE(dest.index() == 1);
  CHECK(std::get<1>(dest) == 42);
  CHECK_FALSE(root.restore_into(host, encoded(domain, 1, 37)));
  CHECK_FALSE(root.restore_into(host, encoded(type_id, 0, 37)));
  CHECK_FALSE(root.restore_into(host, caors::value{}));
  CHECK(root.capture(host).value() == encoded(domain, 0, 42));
  auto built = root.construct(encoded(domain, 91, 53));
  REQUIRE(built);
  CHECK(std::get<0>(*built->try_cast<const native>()) == 53);
  meta::registry_builder bad;
  REQUIRE(bad.type<native>(caors::stable_type_id{type_id})
              .metadata(variant_schema{domain, {5, 5}})
              .commit()
              .ok());
  auto duplicate = bad.build().value();
  plan_set_builder invalid{duplicate};
  REQUIRE(invalid.add_root(duplicate.resolve<native>(), plan_operation::capture).ok());
  CHECK_FALSE(invalid.build());
}

struct ticks {
  int count;
};
struct length {
  explicit length(int n) : value(n) {}
  int value;
};
struct to_ticks {
  static constexpr bool enabled = true;
  using value_type = length;
  using representation_type = ticks;
  static ticks to_representation(const length& l) { return {l.value}; }
  static result<length> from_representation(const ticks& t) {
    if (t.count < 0)
      return caors::unexpected{error{caors::errc::invalid_argument}};
    return length(t.count);
  }
};
struct to_count {
  static constexpr bool enabled = true;
  using value_type = ticks;
  using representation_type = int;
  static int to_representation(const ticks& t) { return t.count; }
  static ticks from_representation(const int& n) { return {n}; }
};
struct ticks_to_length {
  static constexpr bool enabled = true;
  using value_type = ticks;
  using representation_type = length;
  static length to_representation(const ticks& t) { return length(t.count); }
};

template <typename C>
concept has_host_query = requires(meta::any_ref host) { host.template capability<C>(); };
static_assert(!has_host_query<meta::cap::representation>);

TEST_CASE("表达链逐步构造非默认原生对象且失败不写入", "[serialization][capability]") {
  namespace cap = caors::meta::cap;
  constexpr auto a = guid::literal("ee630302-3e66-4b85-bc32-0bb890462808");
  constexpr auto b = guid::literal("44ec2c6c-c351-4b48-9e0c-035bc166658e");
  meta::registry_builder builder;
  REQUIRE(builder.type<length>(caors::stable_type_id{a})
              .metadata(use_capability<cap::representation>{})
              .capability<cap::representation>(cap::model<cap::representation, to_ticks>::make())
              .commit()
              .ok());
  REQUIRE(builder.type<ticks>(caors::stable_type_id{b})
              .metadata(use_capability<cap::representation>{})
              .capability<cap::representation>(cap::model<cap::representation, to_count>::make())
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<length>();
  auto facade = type.capability<cap::representation>();
  REQUIRE(facade);
  auto other = meta::registry_builder{}.build().value();
  ticks foreign{17};
  CHECK_FALSE(facade.from_representation(meta::make_any_ref(other.resolve<ticks>(), foreign)));
  plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root(type, plan_operation::capture | plan_operation::construct |
                                  plan_operation::restore_into)
              .ok());
  const auto compiled_plans = plans.build().value();
  auto root = compiled_plans.find(type).value();
  length value{37};
  auto host = meta::make_any_ref(type, value);
  CHECK(root.capture(host).value() == caors::value{37});
  auto candidate = root.construct(caors::value{51});
  REQUIRE(candidate);
  CHECK(candidate->try_cast<const length>()->value == 51);
  CHECK_FALSE(root.restore_into(host, caors::value{-1}));
  CHECK(value.value == 37);
  REQUIRE(root.restore_into(host, caors::value{41}));
  CHECK(value.value == 41);

  meta::registry_builder cycle;
  REQUIRE(cycle.type<length>(caors::stable_type_id{a})
              .metadata(use_capability<cap::representation>{})
              .capability<cap::representation>(cap::model<cap::representation, to_ticks>::make())
              .commit()
              .ok());
  REQUIRE(
      cycle.type<ticks>(caors::stable_type_id{b})
          .metadata(use_capability<cap::representation>{})
          .capability<cap::representation>(cap::model<cap::representation, ticks_to_length>::make())
          .commit()
          .ok());
  CHECK_FALSE(cycle.build());
}

TEST_CASE("单独提供原生表达转换不会隐式授权持久化", "[serialization][capability]") {
  namespace cap = meta::cap;
  meta::registry_builder builder;
  REQUIRE(
      builder.type<ticks>(caors::stable_type_id::literal("ff59ec2f-0d94-4c8a-aac3-fe927a3a8484"))
          .capability(cap::model<cap::representation, to_count>::make())
          .commit()
          .ok());
  auto registry = builder.build().value();
  REQUIRE(registry.resolve<ticks>().capability<cap::representation>());
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root<ticks>().ok());
  CHECK_FALSE(plans.build());
}

TEST_CASE("单向表达绑定按每个根操作分别检查资格", "[serialization][capability]") {
  namespace cap = caors::meta::cap;
  auto binding = cap::model<cap::representation, to_count>::make();
  binding.ops.from = nullptr;
  meta::registry_builder builder;
  REQUIRE(
      builder.type<ticks>(caors::stable_type_id::literal("e262fb3b-a5ef-455c-b820-d984f03d43de"))
          .metadata(use_capability<cap::representation>{})
          .capability<cap::representation>(binding)
          .commit()
          .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<ticks>();
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture).ok());
  REQUIRE(plans.build());
  REQUIRE(plans.add_root(type, plan_operation::construct).ok());
  CHECK_FALSE(plans.build());
}

} // namespace
