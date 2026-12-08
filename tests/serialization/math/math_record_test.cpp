// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_serialization.h"
#include "caors/data/patch.h"
#include "caors/math.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <catch2/catch_all.hpp>
#include <cstdint>
#include <limits>

TEST_CASE("数学记录提供稳定字段、类型身份和矩阵列序", "[serialization][math]") {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(integration::register_math_records(types));
  auto registry = types.build().value();
  auto vector = registry.resolve<glm::vec3>();
  auto matrix = registry.resolve<glm::mat3>();
  ser::plan_set_builder plans{registry};
  const auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  REQUIRE_FALSE(plans.add_root(vector, operations));
  REQUIRE_FALSE(plans.add_root(matrix, operations));
  REQUIRE_FALSE(plans.add_root<glm::quat>(operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::frustum>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::aabb>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::sphere>(), operations));
  REQUIRE_FALSE(plans.add_root(registry.resolve<math::ray>(), operations));
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto vec_plan = frozen->find(vector);
  REQUIRE(vec_plan);
  caors::vec3 position{1, 2, 3};
  auto source = meta::make_any_ref(vector, position);
  auto captured = vec_plan->capture(source);
  REQUIRE(captured);
  REQUIRE(captured->as_record());
  CHECK(captured->as_record()->type == guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"));
  REQUIRE(captured->as_record()->fields.size() == 3);
  CHECK(captured->as_record()->fields[2].name == "z");
  CHECK_FALSE(ser::json::restore_into(*vec_plan, source, "[9,8,7]"));
  CHECK(position == math::vec3{1, 2, 3});

  auto quat_plan = frozen->find(registry.resolve<caors::quat>()).value();
  caors::quat rotation{1, 0, 0, 0};
  REQUIRE(ser::json::restore_into(quat_plan, rotation, R"({"z":3,"w":4,"x":1,"y":2})"));
  CHECK(rotation == glm::quat{4, 1, 2, 3});
  auto quat_value =
      quat_plan.capture(meta::make_any_ref(registry.resolve<glm::quat>(), rotation)).value();
  REQUIRE(quat_value.as_record());
  CHECK(quat_value.as_record()->type == guid::literal("4c7a7131-724f-4e57-bc0c-eccd4f260474"));

  const caors::mat3 original{{1, 4, 7}, {2, 5, 8}, {3, 6, 9}};
  math::mat3 restored = original;
  auto host = meta::make_any_ref(matrix, restored);
  const auto plan = frozen->find(matrix).value();
  auto value = plan.capture(host).value();
  REQUIRE(value.as_record());
  CHECK(value.as_record()->type == guid::literal("fe1834de-ed67-4ca6-adca-d4406fcccaba"));
  auto columns = ser::reader_node{value}.find("columns");
  REQUIRE(columns);
  REQUIRE(columns->size() == 3);
  auto column = columns->at(0);
  REQUIRE(column);
  auto first = column->find("z");
  REQUIRE(first);
  REQUIRE(first->get_if<float>());
  CHECK(*first->get_if<float>() == 7.0F);
  auto json = ser::json::encode(plan, host.as_const()).value();
  auto wire = ser::messagepack::encode(plan, host.as_const()).value();
  restored = caors::mat3{0};
  REQUIRE(ser::json::restore_into(plan, host, json));
  CHECK(restored == original);
  restored = caors::mat3{0};
  REQUIRE(ser::messagepack::restore_into(plan, host, wire.view()));
  CHECK(restored == original);

  constexpr auto fixture =
      R"({"columns":[{"x":1,"y":4,"z":7},{"x":2,"y":5,"z":8},{"x":3,"y":6,"z":9}]})";
  restored = caors::mat3{0};
  REQUIRE(ser::json::restore_into(plan, host, fixture));
  CHECK(restored == original);
  auto fixture_bytes = ser::messagepack::encode_plain(ser::json::parse(fixture).value()).value();
  restored = caors::mat3{0};
  REQUIRE(ser::messagepack::restore_into(plan, host, fixture_bytes.view()));
  CHECK(restored == original);
  CHECK_FALSE(ser::json::restore_into(plan, host, R"({"columns":[]})"));
  CHECK(restored == original);
}

TEST_CASE("局部变换通过三个具名字段在 JSON 和 MessagePack 中往返", "[serialization][math]") {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(integration::register_math_records(types));
  auto registry = types.build().value();
  auto type = registry.resolve<transform>();
  ser::plan_set_builder plans{registry};
  const auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  REQUIRE_FALSE(plans.add_root(type, operations));
  auto frozen = plans.build().value();
  auto plan = frozen.find(type).value();

  const transform local{{3, -5, 7}, {0.5F, -0.5F, 0.5F, 0.5F}, {-2, 3, 4}};
  auto source = meta::make_any_ref(type, local);
  auto value = plan.capture(source).value();
  REQUIRE(value.as_record());
  CHECK(value.as_record()->type == guid::literal("86864fe6-e765-4888-8616-fde6b951368c"));
  REQUIRE(value.as_record()->fields.size() == 3);
  for (auto name : {"translation", "rotation", "scale"}) {
    CHECK(ser::reader_node{value}.find(name));
  }
  transform restored;
  SECTION("覆盖嵌套字段并从补丁恢复原生变换") {
    const data::value_path path{data::property_step{"translation"}, data::property_step{"x"}};
    const auto edited = data::replace_path(value, path, data::value{8.0F}).value();
    const auto changes = data::diff(value, edited);
    REQUIRE(changes.size() == 1);
    CHECK(changes.front().path.size() == 2);
    const auto patched = data::apply_patch(value, changes).value();
    REQUIRE(plan.restore_into(meta::make_any_ref(type, restored), patched));
    CHECK(restored.translation == vec3{8, -5, 7});
    CHECK(restored.scale == local.scale);
    CHECK(restored.rotation == local.rotation);
    return;
  }
  SECTION("JSON") {
    auto json = ser::json::encode(plan, source).value();
    REQUIRE(ser::json::restore_into(plan, restored, json));
  }
  SECTION("MessagePack") {
    auto bytes = ser::messagepack::encode(plan, source).value();
    REQUIRE(ser::messagepack::restore_into(plan, restored, bytes.view()));
  }
  CHECK(restored.translation == local.translation);
  CHECK(restored.rotation == local.rotation);
  CHECK(restored.scale == local.scale);
  CHECK(math::to_matrix(restored) == math::to_matrix(local));

  // 游戏与编辑器共用存档注册代，读档后可直接用同一组属性修改对象。
  const auto translation = type.find_property("translation");
  const auto instance = meta::make_any_ref(type, restored);
  REQUIRE(translation.try_get<vec3>(instance) == local.translation);
  REQUIRE(translation.try_set(instance, vec3{7, 8, 9}));
  CHECK(restored.translation == vec3{7, 8, 9});
}

TEST_CASE("双精度和整数数学记录在两种格式中保留标量精度", "[serialization][math]") {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(integration::register_math_records(types));
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  const auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  for (auto root : {registry.resolve<math::vec2>(),   registry.resolve<math::vec3>(),
                    registry.resolve<math::mat2>(),   registry.resolve<math::dmat2>(),
                    registry.resolve<math::triangle>(), registry.resolve<math::dtriangle>(),
                    registry.resolve<math::vec4>(),   registry.resolve<math::quat>(),
                    registry.resolve<math::mat3>(),   registry.resolve<math::mat4>(),
                    registry.resolve<math::rect>(),   registry.resolve<math::aabb>(),
                    registry.resolve<math::ray>(),    registry.resolve<math::sphere>(),
                    registry.resolve<math::plane>(),  registry.resolve<math::frustum>(),
                    registry.resolve<math::dvec2>(),  registry.resolve<math::dvec3>(),
                    registry.resolve<math::dvec4>(),  registry.resolve<math::dquat>(),
                    registry.resolve<math::dmat3>(),  registry.resolve<math::dmat4>(),
                    registry.resolve<math::drect>(),  registry.resolve<math::daabb>(),
                    registry.resolve<math::dray>(),   registry.resolve<math::dsphere>(),
                    registry.resolve<math::dplane>(), registry.resolve<math::dfrustum>(),
                    registry.resolve<math::ivec2>(),  registry.resolve<math::ivec3>(),
                    registry.resolve<math::ivec4>(),  registry.resolve<math::irect>(),
                    registry.resolve<math::iaabb>(),  registry.resolve<math::uvec2>(),
                    registry.resolve<math::uvec3>(),  registry.resolve<math::uvec4>()}) {
    REQUIRE_FALSE(plans.add_root(root, operations));
  }
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto round_trip = [&]<typename T>(const T& original) {
    auto type = registry.resolve<T>();
    auto plan = frozen->find(type).value();
    T object = original;
    auto host = meta::make_any_ref(type, object);
    auto json = ser::json::encode(plan, host.as_const()).value();
    auto bytes = ser::messagepack::encode(plan, host.as_const()).value();
    object = {};
    REQUIRE(ser::json::restore_into(plan, host, json));
    CHECK(object == original);
    object = {};
    REQUIRE(ser::messagepack::restore_into(plan, host, bytes.view()));
    CHECK(object == original);
  };

  math::dmat4 transform{0};
  transform[3][1] = 1.0 + std::numeric_limits<double>::epsilon();
  transform[1][3] = -16777217.0;
  round_trip(transform);
  round_trip(math::mat2{{1, 3}, {2, 4}});
  round_trip(math::dmat2{{1, 3}, {2, 4.00000000001}});
  round_trip(math::triangle{{1, 0, 0}, {0, 2, 0}, {0, 0, 3}});
  round_trip(math::dtriangle{{1.00000000001, 0, 0}, {0, 2, 0}, {0, 0, 3}});
  round_trip(math::aabb::empty());
  round_trip(math::iaabb::empty());
  round_trip(math::iaabb{{std::numeric_limits<std::int32_t>::min(), -1, 0},
                         {std::numeric_limits<std::int32_t>::max(), 1, 0}});
  round_trip(math::uvec2{0, std::numeric_limits<std::uint32_t>::max()});
}
