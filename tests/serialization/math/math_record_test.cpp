// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/math_records.h"
#include "caors/serialization/plan_io.h"

#include <catch2/catch_all.hpp>

TEST_CASE("数学记录提供稳定字段、类型身份和矩阵列序", "[serialization][math]") {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(ser::register_math_records(types));
  auto registry = types.build().value();
  auto vector = registry.resolve<math::vec3>();
  auto matrix = registry.resolve<math::mat3>();
  ser::plan_set_builder plans{registry};
  const auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  REQUIRE_FALSE(plans.add_root(vector, operations));
  REQUIRE_FALSE(plans.add_root(matrix, operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::frustum>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::aabb>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::sphere>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::ray>(), operations));
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto vec_plan = frozen->find(vector);
  REQUIRE(vec_plan);
  math::vec3 position{1, 2, 3};
  auto source = meta::make_any_ref(vector, position);
  auto captured = vec_plan->capture(source);
  REQUIRE(captured);
  REQUIRE(captured->as_record());
  CHECK(captured->as_record()->type == guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"));
  REQUIRE(captured->as_record()->fields.size() == 3);
  CHECK(captured->as_record()->fields[2].name == "z");
  CHECK_FALSE(ser::read_json_from(*vec_plan, source, "[9,8,7]"));
  CHECK(position == math::vec3{1, 2, 3});

  const math::mat3 original{{1, 2, 3, 4, 5, 6, 7, 8, 9}};
  math::mat3 restored = original;
  auto host = meta::make_any_ref(matrix, restored);
  const auto plan = frozen->find(matrix).value();
  auto value = plan.capture(host).value();
  auto columns = ser::logical::reader_node{value}.find("columns");
  REQUIRE(columns);
  REQUIRE(columns->size() == 3);
  auto column = columns->at(0);
  REQUIRE(column);
  auto first = column->find("z");
  REQUIRE(first);
  REQUIRE(first->get_if<float>());
  CHECK(*first->get_if<float>() == 7.0F);
  auto json = ser::to_json(plan, host.as_const()).value();
  auto wire = ser::to_messagepack(plan, host.as_const()).value();
  restored = {};
  REQUIRE(ser::read_json_from(plan, host, json));
  CHECK(restored == original);
  restored = {};
  REQUIRE(ser::read_messagepack_from(plan, host, wire.view()));
  CHECK(restored == original);
  CHECK_FALSE(ser::read_json_from(plan, host, R"({"columns":[]})"));
  CHECK(restored == original);
}
