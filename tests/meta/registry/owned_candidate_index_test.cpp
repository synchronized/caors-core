// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry_builder.h"

#include <catch2/catch_all.hpp>
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

namespace {
using namespace caors;
struct left {};
struct right {};
struct both : left, right {};
struct left_only : left {};
using contract = meta::cap::owned_object;
using left_owner = caors::owned_object<left>;
using right_owner = caors::owned_object<right>;
constexpr auto both_id = guid::literal("5c3a708f-cf36-4288-8d90-10a02571a78a");
constexpr auto left_id = guid::literal("d44d74ac-d57d-41a9-b778-4f645886a86b");
}

TEST_CASE("独占候选索引按基类和注册代隔离，重复授权不发布", "[meta][registry]") {
  meta::registry_builder builder;
  CHECK(builder.type<both>(caors::stable_type_id{both_id})
            .polymorphic_as<left>()
            .polymorphic_as<left>()
            .commit() == meta::registration_errc::duplicate_component);
  REQUIRE(builder.type<both>(caors::stable_type_id{both_id})
              .polymorphic_as<left>()
              .polymorphic_as<right>()
              .commit()
              .ok());
  REQUIRE(
      builder.type<left_only>(caors::stable_type_id{left_id}).polymorphic_as<left>().commit().ok());
  auto registry = builder.build().value();
  auto for_left = registry.resolve<left_owner>().capability<contract>().candidates();
  REQUIRE(for_left.size() == 2);
  CHECK(for_left[0].id().value() < for_left[1].id().value());
  CHECK((for_left[0].id() == type_id_of<both>() || for_left[1].id() == type_id_of<both>()));
  CHECK(
      (for_left[0].id() == type_id_of<left_only>() || for_left[1].id() == type_id_of<left_only>()));
  auto for_right = registry.resolve<right_owner>().capability<contract>().candidates();
  REQUIRE(for_right.size() == 1);
  CHECK(for_right.front().same_context_type(registry.resolve<both>()));

  meta::registry_builder next;
  REQUIRE(next.type<both>(caors::stable_type_id{both_id}).polymorphic_as<right>().commit().ok());
  auto next_generation = next.build().value();
  CHECK(next_generation.resolve<left_owner>().capability<contract>().candidates().empty());
  left_owner host;
  auto view = meta::make_any_ref(registry.resolve<left_owner>(), host)
                  .capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK_FALSE(view->emplace(next_generation.resolve<both>()));
  REQUIRE(view->emplace(registry.resolve<both>()));
  CHECK(view->dynamic_type().same_context_type(registry.resolve<both>()));
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("类型提交在任一分配点失败后可用原候选继续登记", "[meta][registry]") {
  std::size_t allocations = 0;
  for (std::size_t step = 0; step <= allocations; ++step) {
    CAPTURE(step);
    tests::failing_resource resource;
    {
      meta::registry_builder builder{meta::registry_options{&resource}};
      auto candidate = builder.type<both>(caors::stable_type_id{both_id}, "retry.both");
      candidate.polymorphic_as<left>().metadata(17).constructor<>()(23);
      const auto before = resource.allocations;
      if (step) {
        resource.fail_at = before + step;
        REQUIRE_THROWS_AS(candidate.commit(), std::bad_alloc);
        candidate.polymorphic_as<right>().constructor<const both&>();
      }
      REQUIRE(candidate.commit().ok());
      if (!step) {
        allocations = resource.allocations - before;
        REQUIRE(allocations > 0);
      }
      CHECK(candidate.commit() == meta::registration_errc::invalid_argument);
      auto generation = builder.build().value();
      auto type = generation.resolve<both>();
      CHECK(generation.resolve(caors::stable_type_id{both_id}).same_context_type(type));
      CHECK(generation.resolve(std::string_view{"retry.both"}).same_context_type(type));
      REQUIRE(type.metadata().find<int>());
      CHECK(*type.metadata().find<int>() == 17);
      REQUIRE(type.constructions().size() == (step ? 2 : 1));
      const auto ctor = type.constructions().front();
      REQUIRE(ctor.metadata().find<int>());
      CHECK(*ctor.metadata().find<int>() == 23);
      REQUIRE(ctor.invoke(type));
      auto candidates = generation.resolve<left_owner>().capability<contract>().candidates();
      REQUIRE(candidates.size() == 1);
      CHECK(candidates.front().same_context_type(type));
      if (step) {
        auto added = generation.resolve<right_owner>().capability<contract>().candidates();
        REQUIRE(added.size() == 1);
        CHECK(added.front().same_context_type(type));
      }
    }
    CHECK(resource.bytes_in_use == 0);
  }
}

TEST_CASE("枚举候选提交失败后原有枚举项和代理仍可用", "[meta][registry]") {
  enum class mode { idle, running };
  tests::failing_resource resource;
  meta::registry_builder builder{meta::registry_options{&resource}};
  auto candidate = builder.type<mode>();
  auto idle = candidate.value("idle", mode::idle);
  idle(11);
  resource.fail_at = resource.allocations + 1;
  REQUIRE_THROWS_AS(candidate.commit(), std::bad_alloc);
  candidate.value("running", mode::running)(22);
  idle(true);
  REQUIRE(candidate.commit().ok());
  auto generation = builder.build().value();
  auto values = generation.resolve<mode>().capability<meta::cap::enumeration>();
  REQUIRE(values.entries().size() == 2);
  REQUIRE(values.find("idle"));
  REQUIRE(values.find("running"));
  const auto& first = values.find("idle")->metadata();
  const auto& second = values.find("running")->metadata();
  REQUIRE(first.find<int>());
  REQUIRE(first.find<bool>());
  REQUIRE(second.find<int>());
  CHECK(*first.find<int>() == 11);
  CHECK(*first.find<bool>());
  CHECK(*second.find<int>() == 22);
}

TEST_CASE("多基类路径索引分配失败后可以追加模块重载并重新冻结", "[meta][registry]") {
  std::size_t allocations = 0;
  for (std::size_t step = 0; step <= allocations; ++step) {
    tests::failing_resource resource;
    {
      meta::registry_builder builder{meta::registry_options{&resource}};
      REQUIRE(builder.type<left>().commit().ok());
      REQUIRE(builder.type<right>().commit().ok());
      REQUIRE(builder.type<both>(caors::stable_type_id{both_id})
                  .base<left>()
                  .base<right>()
                  .commit()
                  .ok());
      auto draft = builder.module("retry");
      REQUIRE(draft.function("read", [] { return 7; }).function("other", [] {}).succeeded());
      const auto before = resource.allocations;
      if (step) {
        resource.fail_at = before + step;
        REQUIRE_THROWS_AS(builder.build(), std::bad_alloc);
        // 模块已整理过一次。追加交错重载使原区间失效，重试必须重新绑定。
        REQUIRE(draft.function("read", [](int value) { return value; }).succeeded());
      }
      auto result = builder.build();
      REQUIRE(result);
      if (!step) {
        allocations = resource.allocations - before;
        REQUIRE(allocations > 0);
      }
      CHECK(result->resolve<both>().bases().size() == 2);
      const auto module = result->find_module("retry");
      REQUIRE(module);
      const auto group = module.find_overloads("read");
      REQUIRE(group.size() == (step ? 2 : 1));
      CHECK(group.at(0).parameter_count() == 0);
      if (step) {
        CHECK(group.at(1).parameter_count() == 1);
        auto value = module.invoke("read", 42);
        REQUIRE(value.try_cast<const int>());
        CHECK(*value.try_cast<const int>() == 42);
      }
      CHECK(module.find_method("other"));
      CHECK(draft.function("late", [] {}).result() == meta::registration_errc::frozen);
    }
    CHECK(resource.bytes_in_use == 0);
  }
}

TEST_CASE("扩展应用期间分配失败可重试，能力和类型、属性注解均只安装一次", "[meta][registry]") {
  struct host {
    int n;
  };
  std::size_t allocations = 0;
  for (std::size_t step = 0; step <= allocations; ++step) {
    tests::failing_resource resource;
    meta::registry_builder builder{meta::registry_options{&resource}};
    REQUIRE(builder.extend<int>().capability<meta::cap::scalar>().metadata(3).commit().ok());
    REQUIRE(builder.type<host>().property<&host::n>("n").commit().ok());
    REQUIRE(builder.extend<host>().metadata(7).property("n", 9).commit().ok());
    const auto before = resource.allocations;
    if (step) {
      resource.fail_at = before + step;
      REQUIRE_THROWS_AS(builder.build(), std::bad_alloc);
    }
    auto generation = builder.build().value();
    if (!step) {
      allocations = resource.allocations - before;
      REQUIRE(allocations >= 2);
    }
    auto integer = generation.resolve(type_id_of<int>());
    // 原生 int 已有固有标量能力，须确认重试后选中的仍是扩展绑定。
    const auto* selected = meta::cap::detail::selected_binding<meta::cap::scalar>(integer);
    REQUIRE(selected);
    CHECK(selected != meta::cap::detail::selected_binding<meta::cap::scalar>(meta::resolve<int>()));
    REQUIRE(integer.metadata().find<int>());
    CHECK(*integer.metadata().find<int>() == 3);
    auto type = generation.resolve<host>();
    REQUIRE(type.metadata().find<int>());
    CHECK(*type.metadata().find<int>() == 7);
    auto field = type.find_property("n");
    REQUIRE(field.metadata().find<int>());
    CHECK(*field.metadata().find<int>() == 9);
  }
}

TEST_CASE("候选索引分配失败后可重试冻结，已冻结的旧代保持独立", "[meta][registry]") {
  tests::failing_resource resource;
  auto original = meta::registry_builder{}.build().value();
  auto old_facade = original.resolve<left_owner>().capability<contract>();
  meta::registry_builder next{meta::registry_options{.internal_resource = &resource}};
  REQUIRE(next.type<both>(caors::stable_type_id{both_id}).polymorphic_as<left>().commit().ok());
  auto pending = next.type<left_only>(caors::stable_type_id{left_id});
  resource.fail_at = resource.allocations + 1;
  REQUIRE_THROWS_AS(next.build(), std::bad_alloc);
  CHECK(old_facade.candidates().empty());
  REQUIRE(pending.commit().ok());
  auto result = next.build();
  REQUIRE(result);
  auto visible = result->resolve<left_owner>().capability<contract>().candidates();
  REQUIRE(visible.size() == 1);
  CHECK(visible.front().same_context_type(result->resolve<both>()));
  CHECK(result->resolve(caors::type_id_of<left_only>()));
  CHECK(old_facade.candidates().empty());
  CHECK_FALSE(next.build());
}
#endif
