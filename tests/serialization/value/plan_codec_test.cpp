// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/error.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/value_json.h"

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
  static error write(logical::writer& out, const sample& item) {
    if (auto e = out.begin_record({}, 1))
      return e;
    if (auto e = out.field("count"))
      return e;
    if (auto e = out.write_i64(item.n))
      return e;
    return out.end_record();
  }
};
struct decode {
  static result<sample> construct(logical::reader_node in) {
    auto child = in.find("count");
    auto* n = child ? child->get_if<std::int64_t>() : nullptr;
    if (!n || *n < 0)
      return unexpected{error{serialization::errc::invalid_argument}};
    return sample{*n};
  }
};
struct update {
  static error restore_into(logical::reader_node in, sample& target) {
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
  REQUIRE_FALSE(builder.type<sample>(sample_id).metadata(codec_of<sample, Codec>()).commit());
  return builder.build().value();
}

TEST_CASE("显式 Codec 经冻结计划采集、独立构造、原位恢复并往返自描述 JSON",
          "[serialization][codec]") {
  auto registry = registry_with_codec<full_codec>();
  auto type = registry.resolve<sample>();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root(type, plan_operation::capture | plan_operation::construct |
                                           plan_operation::restore_into));
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  sample item{47};
  auto ref = meta::any_ref::from(type, &item);
  auto captured = root.capture(ref);
  REQUIRE(captured);
  auto json = encode_value_json(*captured);
  REQUIRE(json);
  auto input = decode_value_json(*json);
  REQUIRE(input);
  auto owned = root.construct(*input);
  REQUIRE(owned);
  REQUIRE(owned->try_get<sample>());
  CHECK(owned->try_get<sample>()->n == 47);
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
    auto status = root.restore_into(ref, core::value{false});
    REQUIRE_FALSE(status);
    CHECK(status.error().cause == serialization::errc::invalid_argument);
    CHECK(item.n == 11);
    CHECK_FALSE(root.construct(core::value{}));
  }
}

TEST_CASE("Codec 三个方向分别授权且不会回退到其他策略", "[serialization][codec]") {
  auto check = []<typename C>(plan_operation good, plan_operation missing) {
    auto registry = registry_with_codec<C>();
    plan_set_builder builder{registry};
    REQUIRE_FALSE(builder.add_root<sample>(good));
    REQUIRE(builder.build());
    REQUIRE_FALSE(builder.add_root<sample>(missing));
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
  REQUIRE_FALSE(types.type<sample>(sample_id).metadata(codec_of<sample, decode>()).commit());
  REQUIRE_FALSE(types.type<envelope>(outer_id)
                    .metadata(record{})
                    .property<&envelope::get, &envelope::set>("inner")(field{})
                    .commit());
  auto registry = types.build().value();
  auto type = registry.resolve<envelope>();
  plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root(type, plan_operation::restore_into));
  auto compiled = plans.build().value();
  auto root = compiled.find(type).value();
  envelope object;
  auto target = meta::any_ref::from(type, &object);
  core::record_field count{"count", core::value{11}};
  core::record_field inner{"inner", core::value::record({}, std::span{&count, 1U}).value()};
  REQUIRE(root.restore_into(target, core::value::record(outer_id, std::span{&inner, 1U}).value()));
  CHECK(object.inner.n == 11);
  inner.content = core::value{};
  auto status =
      root.restore_into(target, core::value::record(outer_id, std::span{&inner, 1U}).value());
  REQUIRE_FALSE(status);
  REQUIRE(status.error().path.size() == 1);
  CHECK(status.error().path.front() == "inner");
  CHECK(object.writes == 1);
}

struct tagged_map {
  static error write(logical::writer& out, const sample& item) {
    if (auto e = out.begin_tagged(core::global_tag{sample_id}))
      return e;
    if (auto e = out.begin_map(1))
      return e;
    if (auto e = out.key(core::value{true}))
      return e;
    if (auto e = out.begin_sequence(core::sequence_mode::identified, 1))
      return e;
    if (auto e = out.element_identity(sample_id))
      return e;
    if (auto e = out.write_i64(item.n))
      return e;
    if (auto e = out.end_sequence())
      return e;
    if (auto e = out.end_map())
      return e;
    return out.end_tagged();
  }
};

TEST_CASE("Codec 的嵌套容器保留标签、键和元素身份并计入共享预算", "[serialization][codec]") {
  auto registry = registry_with_codec<tagged_map>();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<sample>());
  auto plans = builder.build().value();
  const auto type = registry.resolve<sample>();
  auto root = plans.find(type).value();
  sample source{7};
  auto ref = meta::any_ref::from(type, &source);
  execution_options limits{};
  limits.max_nodes = 5;
  limits.max_depth = 4;
  auto value = root.capture(ref, limits);
  REQUIRE(value);
  logical::reader_node tagged{*value};
  REQUIRE(tagged.tag());
  CHECK(*tagged.tag() == core::value_tag{core::global_tag{sample_id}});
  auto map = tagged.content();
  REQUIRE(map);
  auto key = map->key_at(0);
  REQUIRE(key);
  REQUIRE(key->get_if<bool>());
  CHECK(*key->get_if<bool>());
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
  static error write(logical::writer& out, const sample& s) {
    if (s.n == 1) {
      (void)out.write_null();
      (void)out.write_null();
      return {};
    }
    if (auto e = out.begin_sequence(core::sequence_mode::positional, 1))
      return e;
    return {};
  }
};

TEST_CASE("Codec 错误的事件序列不能发布部分值", "[serialization][codec]") {
  auto registry = registry_with_codec<malformed>();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<sample>());
  auto plans = builder.build().value();
  auto type = registry.resolve<sample>();
  auto root = plans.find(type).value();
  for (const int n : {0, 1}) {
    sample value{n};
    auto out = root.capture(meta::any_ref::from(type, &value));
    REQUIRE_FALSE(out);
    CHECK(out.error().cause == serialization::errc::invalid_argument);
  }
}

TEST_CASE("冻结计划拒绝错误的 Codec 宿主与冲突的显式策略", "[serialization][codec]") {
  meta::registry_builder builder;
  struct other {};
  SECTION("错误宿主") {
    REQUIRE_FALSE(builder.type<other>(sample_id).metadata(codec_of<sample, full_codec>()).commit());
  }
  SECTION("同一宿主选择两种策略") {
    REQUIRE_FALSE(builder.type<sample>(sample_id)
                      .metadata(record{})
                      .metadata(codec_of<sample, full_codec>())
                      .commit());
  }
  auto registry = builder.build().value();
  plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root(registry.resolve<other>().registered()
                                   ? registry.resolve<other>()
                                   : registry.resolve<sample>()));
  CHECK_FALSE(plans.build());
}

} // namespace
