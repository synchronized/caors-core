// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization.h"

#include <type_traits>

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "原生序列化组件向调用方传播了 GLM 设置"
#endif

namespace {
struct player_save {
  int level{};
  int score{};
  int get_score() const noexcept { return score; }
  bool set_score(int next) noexcept {
    if (next < 0)
      return false;
    score = next;
    return true;
  }
  bool operator==(const player_save&) const = default;
};

// 完整角色的最后一次赋值不会抛出，适合在候选全部通过后安装。
static_assert(std::is_nothrow_move_assignable_v<player_save>);
static_assert(std::is_nothrow_copy_assignable_v<player_save>);

bool check_load(const caors::serialization::plan& plan, const caors::value& rejected,
                const caors::value& accepted, const player_save& saved) {
  namespace ser = caors::serialization;
  const player_save previous{2, 60};
  player_save live = previous;
  const auto ref = caors::meta::make_any_ref(plan.root_type(), live);
  const auto slot = caors::meta::value_ref::direct(ref);
  const auto replacement = plan.replace(slot, rejected);
  if (replacement || replacement.error().phase != ser::plan_phase::replace ||
      replacement.error().path.size() != 1 || replacement.error().path.front() != "score" ||
      live != previous)
    return false;
  const auto partial = plan.restore_into(ref, rejected);
  if (partial || partial.error().phase != ser::plan_phase::restore_into ||
      partial.error().path != replacement.error().path || live != player_save{9, 60})
    return false;
  return plan.replace(slot, accepted) && live == saved;
}
} // namespace

int main() {
  using namespace caors;
  namespace ser = serialization;
  meta::registry_builder types;
  constexpr auto id = guid::literal("0df39339-e981-4093-980d-a9afefdb0f48");
  if (types.type<player_save>(caors::stable_type_id{id})
          .metadata(ser::record{ser::record_policy::all, 1})
          .constructor<>()
          .property<&player_save::level>("level")
          .property<&player_save::get_score, &player_save::set_score>("score")
          .commit()
          .failed())
    return 1;
  const auto registry = types.build();
  if (!registry)
    return 1;
  const auto type = registry->resolve<player_save>();
  if (type.constructions().size() != 1)
    return 1;
  const auto ctor = type.constructions().match(meta::construction_source::constructor);
  if (!ctor || &ctor.value().metadata() != &type.constructions().front().metadata())
    return 1;
  const auto player = ctor.value().invoke(type);
  if (!player || !player->try_cast<const player_save>())
    return 1;
  ser::plan_set_builder plans{*registry};
  if (plans
          .add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into |
                              ser::plan_operation::replace)
          .failed())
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
  if (ser::json::restore_into(*plan, from_json, R"({"level":9,"score":"bad"})") ||
      from_json != saved)
    return 1;

  // 两个字段都通过 Schema 校验，负分只能由游戏的 setter 拒绝。
  auto bad_json = ser::json::decode(*schema, R"({"level":9,"score":-1})");
  auto encoded = ser::messagepack::encode(*plan, player_save{9, -1});
  if (!bad_json || !encoded)
    return 1;
  auto bad_packed = ser::messagepack::decode(*schema, encoded->view());
  return bad_packed && check_load(*plan, *bad_json, *json_value, saved) &&
                 check_load(*plan, *bad_packed, *packed_value, saved)
             ? 0
             : 1;
}
