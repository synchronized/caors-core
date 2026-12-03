// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_polymorphic_value_wrapper_polymorphic_value_envelope_names_are_configurable_test.cpp

#include "actor_plan_test_support.h"
#include "caors/core/owned_object.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/serialization/error.h"
#include "legacy_field_test_support.h"
#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

TEST_CASE("serialization - polymorphic value envelope names are configurable", "[serialization]") {
  require_polymorphic_value_metadata();

  caors::serialization::context context{};
  context.config.polymorphic.type_field = caors::string_name{"kind"};
  context.config.polymorphic.value_field = caors::string_name{"data"};
  context.config.polymorphic.type_name_field = caors::string_name{"debug_type"};
  context.config.polymorphic.write_type_name = true;

  polymorphic_value_holder holder{};
  auto owner = std::make_unique<polymorphic_value_player>();
  owner->level = 29;
  owner->name = "Uma";
  holder.owner = std::move(owner);

  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields(context, holder, writer).succeeded());
  const auto& json = writer.text();
  const auto value = caors::serialization::parse_json(json);
  REQUIRE(value.succeeded());
  REQUIRE(value->as_record());

  const caors::core::record_field* owner_member = value->find_field("owner");
  REQUIRE(owner_member != nullptr);
  REQUIRE(owner_member->content.as_record());

  CHECK(owner_member->content.find_field("$type") == nullptr);
  CHECK(owner_member->content.find_field("$value") == nullptr);
  CHECK(owner_member->content.find_field("kind") != nullptr);
  CHECK(owner_member->content.find_field("debug_type") != nullptr);

  const caors::core::record_field* stored_value = owner_member->content.find_field("data");
  REQUIRE(stored_value != nullptr);
  REQUIRE(stored_value->content.as_record());

  polymorphic_value_holder decoded{};
  caors::serialization::json_reader input{json};
  const caors::error status = read_legacy_fields(context, decoded, input);
  REQUIRE(status.succeeded());

  auto* decoded_owner = dynamic_cast<polymorphic_value_player*>(decoded.owner.get());
  REQUIRE(decoded_owner != nullptr);
  CHECK(decoded_owner->level == 29);
  CHECK(decoded_owner->name == "Uma");
}

// 原测试文件：serialization_polymorphic_value_wrapper_polymorphic_value_wrappers_reject_unrelated_dynamic_types_test.cpp

#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

TEST_CASE("serialization - polymorphic value wrappers reject unrelated dynamic types",
          "[serialization]") {
  require_polymorphic_value_metadata();

  caors::vector<caors::core::record_field> enemy_fields;
  enemy_fields.push_back(caors::core::record_field{
      "danger",
      caors::core::value(std::int64_t{9}),
  });

  caors::vector<caors::core::record_field> owner_envelope;
  owner_envelope.push_back(caors::core::record_field{
      "$type",
      caors::core::value(enemy_guid.value.string()),
  });
  owner_envelope.push_back(caors::core::record_field{
      "$value",
      caors::core::value::record({}, enemy_fields).value(),
  });

  caors::vector<caors::core::record_field> holder_fields;
  holder_fields.push_back(caors::core::record_field{
      "owner",
      caors::core::value::record({}, owner_envelope).value(),
  });

  polymorphic_value_holder decoded{};
  const auto dom_value = caors::core::value::record({}, holder_fields).value();
  caors::serialization::field_value_reader dom_reader{dom_value};
  const caors::error status = read_legacy_fields({}, decoded, dom_reader);

  CHECK(status.failed());
  CHECK(status == caors::serialization::errc::invalid_type);
  CHECK(decoded.owner == nullptr);
}

// 原测试文件：serialization_polymorphic_value_wrapper_polymorphic_value_wrappers_roundtrip_derived_values_test.cpp

#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

TEST_CASE("serialization - polymorphic value wrappers roundtrip derived values",
          "[serialization]") {
  require_polymorphic_value_metadata();

  polymorphic_value_holder holder{};
  auto owner = std::make_unique<polymorphic_value_player>();
  owner->level = 31;
  owner->name = "Lin";
  holder.owner = std::move(owner);

  auto shared = std::make_shared<polymorphic_value_player>();
  shared->level = 37;
  shared->name = "Nia";
  holder.shared = std::move(shared);

  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields({}, holder, writer).succeeded());
  const auto& json = writer.text();

  polymorphic_value_holder decoded{};
  caors::serialization::json_reader input{json};
  const caors::error status = read_legacy_fields({}, decoded, input);
  REQUIRE(status.succeeded());

  auto* decoded_owner = dynamic_cast<polymorphic_value_player*>(decoded.owner.get());
  REQUIRE(decoded_owner != nullptr);
  CHECK(decoded_owner->level == 31);
  CHECK(decoded_owner->name == "Lin");

  auto* decoded_shared = dynamic_cast<polymorphic_value_player*>(decoded.shared.get());
  REQUIRE(decoded_shared != nullptr);
  CHECK(decoded_shared->level == 37);
  CHECK(decoded_shared->name == "Nia");
}

// 原测试文件：serialization_polymorphic_value_wrapper_polymorphic_value_wrappers_write_type_envelopes_test.cpp

#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

namespace {
struct owned_player_record {
  caors::core::owned_object<polymorphic_value_actor> owner;
};
} // namespace

TEST_CASE("冻结记录按获准派生类型的 GUID 采集并恢复独占字段", "[serialization]") {
  namespace ser = caors::serialization;
  using player = polymorphic_value_player;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<player>(player_guid.value)
                    .polymorphic_as<polymorphic_value_actor>()
                    .property<&player::level>("level")
                    .property<&player::name>("name")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  REQUIRE_FALSE(
      types.type<owned_player_record>(caors::guid::literal("28e214af-82e0-4885-ad8b-220404bdc431"))
          .property<&owned_player_record::owner>("owner")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto [plans, type] = record_plans<owned_player_record>(types);
  const auto plan = plans.find(type).value();
  owned_player_record source{caors::core::make_owned_as<polymorphic_value_actor, player>()};
  auto* native = static_cast<player*>(source.owner.get());
  native->level = 17;
  native->name = "Ada";
  const auto value = plan.capture(caors::meta::make_any_ref(type, std::as_const(source)));
  REQUIRE(value);
  const auto* owner = value->find_field("owner");
  REQUIRE(owner);
  const auto* tagged = owner->content.as_tagged();
  REQUIRE(tagged);
  const auto* tag = std::get_if<caors::core::global_tag>(&tagged->tag);
  REQUIRE(tag);
  CHECK(tag->id == player_guid.value);
  owned_player_record decoded{};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  const auto* restored = dynamic_cast<const player*>(decoded.owner.get());
  REQUIRE(restored);
  CHECK(restored != native);
  CHECK(restored->level == 17);
  CHECK(restored->name == "Ada");
}

namespace {
struct isolated_player : polymorphic_value_actor {
  int score = 0;
};
} // namespace

TEST_CASE("内联指针在调用方注册表解析和恢复仅在本代登记的派生类型", "[serialization]") {
  caors::meta::registry registry;
  caors::meta::context types{registry};
  caors::serialization::context context;
  context.type_context = &types;

  REQUIRE_FALSE(caors::registration::type_<polymorphic_value_actor>(types, "local.actor")
                    .guid(actor_guid)
                    .serialization()
                    .commit());
  REQUIRE_FALSE(caors::registration::type_<isolated_player>(types, "local.player")
                    .guid(player_guid)
                    .parent<polymorphic_value_actor>()
                    .meta()
                    .property("score", &isolated_player::score)
                    .serialization()
                    .commit());
  REQUIRE_FALSE(caors::registration::type_<polymorphic_value_holder>(types, "local.holder")
                    .meta()
                    .property("owner", &polymorphic_value_holder::owner)
                    .serialization()
                    .commit());

  polymorphic_value_holder source;
  auto player = std::make_unique<isolated_player>();
  player->score = 37;
  source.owner = std::move(player);
  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields(context, source, writer).succeeded());
  const auto& json = writer.text();
  polymorphic_value_holder restored;
  caors::serialization::json_reader input{json};
  REQUIRE_FALSE(read_legacy_fields(context, restored, input));
  const auto* actual = dynamic_cast<const isolated_player*>(restored.owner.get());
  REQUIRE(actual);
  CHECK(actual->score == 37);
}
