// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/serialization/json.h"
#include "container/owned_int_test_support.h"

namespace {
using namespace caors;
using namespace caors::tests::serialization;
namespace ser = caors::serialization;

struct links {
  links* next{};
  std::shared_ptr<int> shared;
  std::unique_ptr<int> owned;
  std::reference_wrapper<int> borrowed;
  std::optional<int> score;
};

constexpr auto links_id = guid::literal("c591d302-915f-48f0-9805-4f5aea80cd05");

template <auto Member> void check_unsupported_field(std::string_view name) {
  meta::registry_builder types;
  REQUIRE(types.type<links>(caors::stable_type_id{links_id})
              .property<Member>(name)
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto registry = types.build().value();
  for (const auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder builder{registry};
    REQUIRE(builder.add_root<links>(operation).ok());
    auto frozen = builder.build();
    REQUIRE_FALSE(frozen);
    CHECK(frozen.error().cause == ser::errc::unsupported);
    REQUIRE(frozen.error().path.size() == 1);
    CHECK(frozen.error().path.front() == name);
  }
}

TEMPLATE_TEST_CASE("普通 Record 注解不授权指针或借用根类型", "[serialization]", int*,
                   std::shared_ptr<int>, std::unique_ptr<int>, std::weak_ptr<int>,
                   std::reference_wrapper<int>) {
  meta::registry_builder types;
  REQUIRE(types.type<TestType>(caors::stable_type_id{links_id}).commit().ok());
  REQUIRE(types.extend<TestType>().metadata(ser::record{}).commit().ok());
  auto registry = types.build().value();
  for (auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<TestType>(operation).ok());
    auto frozen = plans.build();
    REQUIRE_FALSE(frozen);
    CHECK(frozen.error().cause == ser::errc::unsupported);
  }
}

TEST_CASE("选中的指针和借用字段需要持久化策略，冻结失败时指出字段", "[serialization]") {
  check_unsupported_field<&links::next>("next");
  check_unsupported_field<&links::shared>("shared");
  check_unsupported_field<&links::owned>("owned");
  check_unsupported_field<&links::borrowed>("borrowed");
}

TEST_CASE("冻结记录只读写选中的 Optional，自引用和借用保持原状", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<links>(caors::stable_type_id{links_id})
              .property<&links::next>("next")
              .property<&links::borrowed>("borrowed")
              .property<&links::score>("score")(ser::field{})
              .commit()
              .ok());
  REQUIRE(types.extend<links>().metadata(ser::record{}).commit().ok());
  auto [plans, type] = record_plans<links>(types);
  auto plan = plans.find(type).value();
  int backing = 11;
  links actor{nullptr, {}, {}, std::ref(backing), {}};
  actor.next = &actor;
  auto target = meta::make_any_ref(type, actor);
  CHECK(caors::serialization::json::encode(plan, actor).value() == R"({"score":null})");
  CHECK_FALSE(caors::serialization::json::restore_into(plan, actor, R"({"score":"bad"})"));
  CHECK_FALSE(actor.score);
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"score":17})"));
  CHECK(actor.score == 17);
  CHECK(caors::serialization::json::encode(plan, actor).value() == R"({"score":17})");
  const auto saved = plan.capture(target);
  REQUIRE(saved);
  CHECK_FALSE(caors::serialization::json::restore_into(plan, actor, R"({"score":"bad"})"));
  CHECK(actor.score == 17);
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"score":null})"));
  CHECK_FALSE(actor.score);
  REQUIRE(plan.restore_into(target, *saved));
  CHECK(actor.score == 17);
  CHECK(actor.next == &actor);
  CHECK(&actor.borrowed.get() == &backing);
  CHECK(backing == 11);
}

TEST_CASE("独占指针字段显式选用可空整数表达后可新建、替换和清空", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(register_owned_int(types).ok());
  REQUIRE(types.type<links>(caors::stable_type_id{links_id})
              .property<&links::owned>("owned")(ser::field{})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto [plans, type] = record_plans<links>(types);
  auto plan = plans.find(type).value();
  int backing = 0;
  links actor{nullptr, {}, {}, std::ref(backing), {}};
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"owned":5})"));
  REQUIRE(actor.owned);
  CHECK(*actor.owned == 5);
  auto* installed = actor.owned.get();
  CHECK_FALSE(caors::serialization::json::restore_into(plan, actor, R"({"owned":"bad"})"));
  CHECK(actor.owned.get() == installed);
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"owned":9})"));
  REQUIRE(actor.owned);
  CHECK(*actor.owned == 9);
  CHECK(caors::serialization::json::encode(plan, actor).value() == R"({"owned":9})");
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"owned":null})"));
  CHECK_FALSE(actor.owned);
}

TEST_CASE("显式登记借用值的 getter 和 setter 可更新原对象", "[serialization]") {
  struct borrowed_score {
    std::reference_wrapper<int> value;
    int get() const { return value.get(); }
    void set(int score) { value.get() = score; }
  };
  meta::registry_builder types;
  REQUIRE(types
              .type<borrowed_score>(
                  caors::stable_type_id::literal("65b308ec-4bfd-4404-9c4b-237685361b2a"))
              .property<&borrowed_score::get, &borrowed_score::set>("score")(ser::field{})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto [plans, type] = record_plans<borrowed_score>(types);
  auto plan = plans.find(type).value();
  int score = 7;
  borrowed_score actor{std::ref(score)};
  CHECK(caors::serialization::json::encode(plan, actor).value() == R"({"score":7})");
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"score":11})"));
  CHECK_FALSE(caors::serialization::json::restore_into(plan, actor, R"({"score":null})"));
  CHECK(&actor.value.get() == &score);
  CHECK(score == 11);
}

TEST_CASE("透明 Optional 的两层空值在冻结时拒绝", "[serialization]") {
  meta::registry_builder types;
  auto registry = types.build().value();
  for (const auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder builder{registry};
    REQUIRE(builder.add_root<std::optional<std::optional<int>>>(operation).ok());
    const auto result = builder.build();
    REQUIRE_FALSE(result);
    CHECK(result.error().cause == ser::errc::unsupported);
  }
}

TEST_CASE("冻结计划按逻辑深度限制递归记录的采集和恢复", "[serialization]") {
  struct node {
    std::vector<node> children;
  };
  const auto id = guid::literal("7a9b0cc4-6800-4776-9261-c89cd9967639");
  auto [plans, type] = single_field_plans<node, &node::children>(id, "children");
  auto plan = plans.find(type).value();
  node tree;
  tree.children.emplace_back();
  auto source = meta::make_any_ref(type, tree);
  ser::execution_options limits{.max_depth = 4};
  const auto saved = plan.capture(source, limits);
  REQUIRE(saved);
  node restored;
  auto target = meta::make_any_ref(type, restored);
  --limits.max_depth;
  const auto capture = plan.capture(source, limits);
  REQUIRE_FALSE(capture);
  CHECK(capture.error().cause == ser::errc::recursion_limit);
  const auto restore = plan.restore_into(target, *saved, limits);
  REQUIRE_FALSE(restore);
  CHECK(restore.error().cause == ser::errc::recursion_limit);
  CHECK(restored.children.empty());
  ++limits.max_depth;
  REQUIRE(plan.restore_into(target, *saved, limits));
  REQUIRE(restored.children.size() == 1);
  CHECK(restored.children.front().children.empty());
}
} // namespace
