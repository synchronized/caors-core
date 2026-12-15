// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划读写嵌套记录和记录数组", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<nested_stats>(
                  caors::stable_type_id::literal("5e553268-eea0-456c-a571-51eb581be86b"))
              .property<&nested_stats::level>("level")
              .property<&nested_stats::score>("score")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types
              .type<nested_vector_actor>(
                  caors::stable_type_id::literal("ab003e08-6f08-4553-b251-ebfefe17d289"))
              .property<&nested_vector_actor::stats>("stats")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types
              .type<nested_actor>(
                  caors::stable_type_id::literal("061c78aa-5201-4c5e-bb90-c547c37e88a5"))
              .property<&nested_actor::id>("id")
              .property<&nested_actor::stats>("stats")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root<nested_vector_actor>(ser::plan_operation::capture |
                                             ser::plan_operation::restore_into)
              .ok());
  REQUIRE(
      plans.add_root<nested_actor>(ser::plan_operation::capture | ser::plan_operation::restore_into)
          .ok());
  const auto frozen = plans.build().value();
  const auto plan = frozen.find(registry.resolve<nested_vector_actor>()).value();

  constexpr std::string_view fixture =
      R"({"stats":[{"level":1,"score":2.5},{"level":3,"score":4.5}]})";
  nested_vector_actor actor{};
  actor.stats.push_back(nested_stats{1, 2.5F});
  actor.stats.push_back(nested_stats{3, 4.5F});
  const auto json = ser::json::encode(plan, actor);
  REQUIRE(json);
  CHECK(*json == fixture);

  nested_vector_actor loaded{};
  REQUIRE(ser::json::restore_into(plan, loaded, fixture));
  REQUIRE(loaded.stats.size() == 2);
  CHECK(loaded.stats[0].level == 1);
  CHECK(loaded.stats[0].score == 2.5F);
  CHECK(loaded.stats[1].level == 3);
  CHECK(loaded.stats[1].score == 4.5F);

  const auto actor_plan = frozen.find(registry.resolve<nested_actor>()).value();
  nested_actor record{7, {3, 12.5F}};
  auto captured =
      actor_plan.capture(caors::meta::make_any_ref(actor_plan.root_type(), record)).value();
  CHECK(ser::json::encode(actor_plan, record).value() ==
        R"({"id":7,"stats":{"level":3,"score":12.5}})");
  record = {};
  REQUIRE(
      actor_plan.restore_into(caors::meta::make_any_ref(actor_plan.root_type(), record), captured));
  CHECK(record.stats.level == 3);
  auto bytes = ser::messagepack::encode(actor_plan, nested_actor{9, {4, 15.25F}}).value();
  REQUIRE(ser::messagepack::restore_into(actor_plan, record, bytes.view()));
  CHECK(record.id == 9);
  CHECK(record.stats.level == 4);
  CHECK(record.stats.score == 15.25F);
}
