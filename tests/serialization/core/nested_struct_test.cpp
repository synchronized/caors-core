// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_io.h"
#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划按普通 JSON 读写嵌套记录数组", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(
      types.type<nested_stats>(caors::guid::literal("5e553268-eea0-456c-a571-51eb581be86b"))
          .property<&nested_stats::level>("level")
          .property<&nested_stats::score>("score")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  REQUIRE_FALSE(
      types.type<nested_vector_actor>(caors::guid::literal("ab003e08-6f08-4553-b251-ebfefe17d289"))
          .property<&nested_vector_actor::stats>("stats")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<nested_vector_actor>(ser::plan_operation::capture |
                                                    ser::plan_operation::restore_into));
  const auto frozen = plans.build().value();
  const auto plan = frozen.find(registry.resolve<nested_vector_actor>()).value();

  constexpr std::string_view fixture =
      R"({"stats":[{"level":1,"score":2.5},{"level":3,"score":4.5}]})";
  nested_vector_actor actor{};
  actor.stats.push_back(nested_stats{1, 2.5F});
  actor.stats.push_back(nested_stats{3, 4.5F});
  const auto json = ser::to_json(plan, actor);
  REQUIRE(json);
  CHECK(*json == fixture);

  nested_vector_actor loaded{};
  REQUIRE(ser::read_json_from(plan, loaded, fixture));
  REQUIRE(loaded.stats.size() == 2);
  CHECK(loaded.stats[0].level == 1);
  CHECK(loaded.stats[0].score == 2.5F);
  CHECK(loaded.stats[1].level == 3);
  CHECK(loaded.stats[1].score == 4.5F);
}

// 原测试文件：serialization_nested_struct_recursively_deserializes_nested_reflected_structs_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - recursively deserializes nested reflected structs", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<nested_stats>("caors.test.serialization.nested_stats")
          .meta()
          .property("level", &nested_stats::level)
          .property("score", &nested_stats::score)
          .serialization()
          .commit()));
  REQUIRE(registration_result_ok(
      caors::registration::type_<nested_actor>("caors.test.serialization.nested_actor")
          .meta()
          .property("id", &nested_actor::id)
          .property("stats", &nested_actor::stats)
          .serialization()
          .commit()));

  caors::vector<caors::core::record_field> stats_members;
  stats_members.push_back(caors::core::record_field{
      "level",
      caors::core::value(std::int64_t{4}),
  });
  stats_members.push_back(caors::core::record_field{
      "score",
      caors::core::value(15.25),
  });

  caors::vector<caors::core::record_field> actor_members;
  actor_members.push_back(caors::core::record_field{
      "id",
      caors::core::value(std::int64_t{9}),
  });
  actor_members.push_back(caors::core::record_field{
      "stats",
      caors::core::value::record({}, stats_members).value(),
  });

  nested_actor actor{};
  const caors::error result =
      caors::read_value_from(actor, caors::core::value::record({}, actor_members).value());

  REQUIRE(result.succeeded());
  CHECK(actor.id == 9);
  CHECK(actor.stats.level == 4);
  CHECK(actor.stats.score == Catch::Approx(15.25));
}

// 原测试文件：serialization_nested_struct_recursively_serializes_nested_reflected_structs_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - recursively serializes nested reflected structs", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<nested_stats>("caors.test.serialization.nested_stats")
          .meta()
          .property("level", &nested_stats::level)
          .property("score", &nested_stats::score)
          .serialization()
          .commit()));
  REQUIRE(registration_result_ok(
      caors::registration::type_<nested_actor>("caors.test.serialization.nested_actor")
          .meta()
          .property("id", &nested_actor::id)
          .property("stats", &nested_actor::stats)
          .serialization()
          .commit()));

  const nested_actor actor{7, nested_stats{3, 12.5F}};
  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);

  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"id":7,"stats":{"level":3,"score":12.5}})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  REQUIRE(value->as_record());
  const caors::core::record_field* stats = value->find_field("stats");
  REQUIRE(stats != nullptr);
  REQUIRE(stats->content.as_record());
  const caors::core::record_field* level = stats->content.find_field("level");
  REQUIRE(level != nullptr);
  CHECK(*level->content.get_if<std::int64_t>() == 3);
}
