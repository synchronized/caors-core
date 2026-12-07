// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/native.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "原生序列化组件向调用方传播了 GLM 设置"
#endif

namespace {
struct player_save {
  int level{};
  int score{};
  bool operator==(const player_save&) const = default;
};
} // namespace

int main() {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  constexpr auto id = guid::literal("0df39339-e981-4093-980d-a9afefdb0f48");
  if (types.type<player_save>(id)
          .metadata(ser::record{ser::record_policy::all, 1})
          .property<&player_save::level>("level")
          .property<&player_save::score>("score")
          .commit())
    return 1;
  const auto registry = types.build();
  if (!registry)
    return 1;
  const auto type = registry->resolve<player_save>();
  ser::plan_set_builder plans{*registry};
  if (plans.add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into))
    return 1;
  const auto frozen = plans.build();
  if (!frozen)
    return 1;
  const auto plan = frozen->find(type);
  if (!plan)
    return 1;

  const player_save saved{4, 730};
  const auto json = ser::json::encode(*plan, saved);
  const auto packed = ser::messagepack::encode(*plan, saved);
  const auto schema = plan->export_schema();
  const auto captured = plan->capture(meta::make_any_ref(type, saved));
  if (!json || !packed || !schema || !captured)
    return 1;
  const auto json_value = ser::json::decode(*schema, *json);
  const auto packed_value = ser::messagepack::decode(*schema, packed->view());
  if (!json_value || !packed_value || *json_value != *captured || *packed_value != *captured)
    return 1;

  player_save from_json{}, from_packed{};
  if (!ser::json::restore_into(*plan, from_json, *json) || from_json != saved ||
      !ser::messagepack::restore_into(*plan, from_packed, packed->view()) || from_packed != saved)
    return 1;

  // 第二个字段类型错误时，预检必须保住第一个字段的原值。
  return !ser::json::restore_into(*plan, from_json, R"({"level":9,"score":"bad"})") &&
                 from_json == saved
             ? 0
             : 1;
}
