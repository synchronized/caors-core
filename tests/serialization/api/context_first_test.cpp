// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/arena_resource.h"
#include "actor_plan_test_support.h"
#include "caors/memory/tracking.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"

using namespace caors::tests::serialization;

namespace caors::tests::serialization::api {

struct context_local_actor {
  int value = 0;
};

} // namespace caors::tests::serialization::api

namespace {

TEST_CASE("冻结 Plan 的 JSON 和逻辑读入在暂存作用域结束后保留结果", "[serialization][memory]") {
  using caors::tests::serialization::api::context_local_actor;
  namespace ser = caors::serialization;
  auto [plans, type] = single_field_plans<context_local_actor, &context_local_actor::value>(
      caors::guid::literal("ccacdfb8-8ead-4b3c-b104-dd75063bb95e"), "value");
  const auto plan = plans.find(type).value();
  const context_local_actor source{507};
  context_local_actor target{};
  caors::tracking_resource upstream{&caors::base::default_resource()};
  caors::string json;
  {
    caors::core::arena_resource scratch{64, &upstream};
    ser::execution_options options{.scratch_resource = &scratch};
    {
      caors::core::arena_scope scope{scratch};
      auto written = caors::serialization::json::encode(plan, source, options);
      REQUIRE(written);
      json = std::move(*written);
    }
    {
      caors::core::arena_scope scope{scratch};
      auto reader = ser::json::open_reader(plan, json, options);
      REQUIRE(reader);
      REQUIRE(
          plan.restore_into(caors::meta::make_any_ref(type, target), (*reader)->root(), options));
    }
    {
      caors::core::arena_scope scope{scratch};
      CHECK_FALSE(caors::serialization::json::restore_into(plan, target, R"({"value":)", options));
    }
    CHECK(scratch.statistics().peak_bytes_in_use > 0);
    CHECK(scratch.statistics().bytes_in_use == 0);
    CHECK(scratch.statistics().mark_count == scratch.statistics().rewind_count);
  }
  CHECK(json == R"({"value":507})");
  CHECK(target.value == 507);
  CHECK(upstream.statistics().bytes_in_use == 0);
}

TEST_CASE("同一 C++ 类型在不同注册代使用各自冻结的字段名", "[serialization]") {
  using caors::tests::serialization::api::context_local_actor;
  namespace ser = caors::serialization;
  constexpr auto id = caors::guid::literal("ccacdfb8-8ead-4b3c-b104-dd75063bb95e");
  auto [local_plans, local_type] =
      single_field_plans<context_local_actor, &context_local_actor::value>(id, "local");
  auto [other_plans, other_type] =
      single_field_plans<context_local_actor, &context_local_actor::value>(id, "other");
  const auto local = local_plans.find(local_type).value();
  const auto other = other_plans.find(other_type).value();
  context_local_actor actor{42};
  const auto json = caors::serialization::json::encode(local, actor);
  REQUIRE(json);
  CHECK(*json == R"({"local":42})");
  const auto foreign = local.capture(caors::meta::make_any_ref(other_type, actor));
  REQUIRE_FALSE(foreign);
  CHECK(foreign.error().cause == ser::errc::invalid_type);
  context_local_actor restored{};
  CHECK_FALSE(caors::serialization::json::restore_into(other, restored, *json));
  CHECK(restored.value == 0);
  REQUIRE(caors::serialization::json::restore_into(local, restored, *json));
  CHECK(restored.value == 42);
  REQUIRE(caors::serialization::json::restore_into(other, restored, R"({"other":9})"));
  CHECK(restored.value == 9);
}
} // namespace
