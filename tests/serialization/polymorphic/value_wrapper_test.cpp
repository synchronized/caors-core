// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_polymorphic_value_wrapper_polymorphic_value_envelope_names_are_configurable_test.cpp

#include "caors/serialization/error.h"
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

  const caors::serialization::value_result value = caors::to_value(context, holder);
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

  caors::serialization::json_field_writer writer;
  REQUIRE(caors::serialize(context, holder, writer).succeeded());
  const auto& json = writer.text();
  CHECK(json.find("kind") != caors::string::npos);
  CHECK(json.find("data") != caors::string::npos);
  CHECK(json.find("debug_type") != caors::string::npos);

  polymorphic_value_holder decoded{};
  caors::serialization::json_reader input{json};
  const caors::error status = caors::deserialize(context, decoded, input);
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
  const caors::error status = caors::deserialize(decoded, dom_reader);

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
  REQUIRE(caors::serialize(holder, writer).succeeded());
  const auto& json = writer.text();

  polymorphic_value_holder decoded{};
  caors::serialization::json_reader input{json};
  const caors::error status = caors::deserialize(decoded, input);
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

TEST_CASE("serialization - polymorphic value wrappers write type envelopes", "[serialization]") {
  require_polymorphic_value_metadata();

  polymorphic_value_holder holder{};
  auto owner = std::make_unique<polymorphic_value_player>();
  owner->level = 17;
  owner->name = "Ada";
  holder.owner = std::move(owner);

  auto shared = std::make_shared<polymorphic_value_player>();
  shared->level = 23;
  shared->name = "Mina";
  holder.shared = std::move(shared);

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, holder);
  REQUIRE(value.succeeded());
  REQUIRE(value->as_record());

  const caors::core::record_field* owner_member = value->find_field("owner");
  REQUIRE(owner_member != nullptr);
  REQUIRE(owner_member->content.as_record());

  const caors::core::record_field* type_member = owner_member->content.find_field("$type");
  REQUIRE(type_member != nullptr);
  REQUIRE(type_member->content.as_string());
  CHECK(std::string_view{type_member->content.as_string()->data(),
                         type_member->content.as_string()->size()} ==
        std::string_view{player_guid.value.string()});

  const caors::core::record_field* stored_value = owner_member->content.find_field("$value");
  REQUIRE(stored_value != nullptr);
  REQUIRE(stored_value->content.as_record());
  CHECK(stored_value->content.find_field("level") != nullptr);
  CHECK(stored_value->content.find_field("name") != nullptr);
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
  REQUIRE(caors::serialize(context, source, writer).succeeded());
  const auto& json = writer.text();
  polymorphic_value_holder restored;
  caors::serialization::json_reader input{json};
  REQUIRE_FALSE(caors::deserialize(context, restored, input));
  const auto* actual = dynamic_cast<const isolated_player*>(restored.owner.get());
  REQUIRE(actual);
  CHECK(actual->score == 37);
}
