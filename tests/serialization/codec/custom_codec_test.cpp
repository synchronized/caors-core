// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <array>
#include <cstdint>
#include <limits>
#include <utility>
#include <variant>

namespace {
using namespace caors::tests::serialization;
using namespace caors;
namespace ser = caors::serialization;

struct policy_custom_codec_value {
  int value = 0;
};

struct policy_custom_codec_actor {
  policy_custom_codec_value value{};
};

template <int Offset> struct offset_codec {
  static constexpr bool nullable = false;
  static ser::data_schema schema() {
    return ser::data_schema::build(std::array<ser::schema_node, 1>{caors::value_kind::int64})
        .value();
  }
  static error write(ser::writer& out, const policy_custom_codec_value& source) {
    return out.write_i64(static_cast<std::int64_t>(source.value) + Offset);
  }
  static error restore_into(ser::reader_node in, policy_custom_codec_value& target) {
    const auto* encoded = in.get_if<std::int64_t>();
    constexpr auto min = static_cast<std::int64_t>(std::numeric_limits<int>::min()) + Offset;
    constexpr auto max = static_cast<std::int64_t>(std::numeric_limits<int>::max()) + Offset;
    if (!encoded || *encoded < min || *encoded > max)
      return ser::errc::invalid_argument;
    target.value = static_cast<int>(*encoded - Offset);
    return {};
  }
};

constexpr auto record_id = guid::literal("bf3a36d5-6ff2-4c41-ae2d-a241721cd7cb");

void register_actor(meta::registry_builder& types, std::uint32_t version) {
  REQUIRE(types.type<policy_custom_codec_actor>(caors::stable_type_id{record_id})
              .property<&policy_custom_codec_actor::value>("value")(ser::field{})
              .metadata(ser::record{.version = version})
              .commit()
              .ok());
}

template <int Offset> auto codec_record_plans(std::uint32_t version) {
  meta::registry_builder types;
  register_actor(types, version);
  const auto id = guid::literal("e2aa8aaa-7778-4189-a6fd-cd9cc7206902");
  REQUIRE(types.type<policy_custom_codec_value>(caors::stable_type_id{id})
              .capability(ser::cap::codec::of<policy_custom_codec_value, offset_codec<Offset>>())
              .commit()
              .ok());
  return record_plans<policy_custom_codec_actor>(types);
}

TEST_CASE("冻结记录中的自定义 Codec 由所属注册代决定", "[serialization][codec]") {
  auto [first, first_type] = codec_record_plans<100>(1);
  auto [second, second_type] = codec_record_plans<200>(2);
  auto a = first.find(first_type).value();
  auto b = second.find(second_type).value();
  const auto version_of = [](const ser::plan& plan) {
    const auto schema = plan.export_schema().value();
    const auto& record = std::get<ser::schema_record>(schema.nodes()[schema.root()]);
    CHECK(record.type == record_id);
    return record.version;
  };
  CHECK(version_of(a) == 1);
  CHECK(version_of(b) == 2);
  policy_custom_codec_actor actor{{42}};
  const auto snapshot = b.capture(meta::make_any_ref(second_type, std::as_const(actor)));
  REQUIRE(snapshot);
  REQUIRE(snapshot->find_field("value"));
  CHECK(snapshot->find_field("value")->content == caors::value{std::int64_t{242}});
  policy_custom_codec_actor restored{};
  REQUIRE(a.restore_into(meta::make_any_ref(first_type, restored), *snapshot));
  CHECK(restored.value.value == 142);
  const auto foreign = a.restore_into(meta::make_any_ref(second_type, restored), *snapshot);
  REQUIRE_FALSE(foreign);
  CHECK(foreign.error().cause == ser::errc::invalid_type);
  CHECK(restored.value.value == 142);
  const auto packed = ser::messagepack::encode(b, actor).value();
  REQUIRE(ser::messagepack::restore_into(b, restored, packed.view()));
  CHECK(restored.value.value == 42);
  REQUIRE(ser::messagepack::restore_into(a, restored, packed.view()));
  CHECK(restored.value.value == 142);
  CHECK(caors::serialization::json::encode(a, actor).value() == R"({"value":142})");
  CHECK(caors::serialization::json::encode(b, actor).value() == R"({"value":242})");
  REQUIRE(caors::serialization::json::restore_into(a, actor, R"({"value":207})"));
  CHECK(actor.value.value == 107);
  REQUIRE(caors::serialization::json::restore_into(b, actor, R"({"value":207})"));
  CHECK(actor.value.value == 7);
  const auto rejected =
      caors::serialization::json::restore_into(b, actor, R"({"value":-9223372036854775808})");
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::invalid_argument);
  CHECK(rejected.error().path == caors::vector<caors::string>{"value"});
  CHECK(actor.value.value == 7);

  // 新注册代需要自行登记字段类型的持久化策略。
  meta::registry_builder types;
  register_actor(types, 1);
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<policy_custom_codec_actor>(ser::plan_operation::capture).ok());
  const auto missing = builder.build();
  REQUIRE_FALSE(missing);
  CHECK(missing.error().cause == ser::errc::unsupported);
  CHECK(missing.error().path == caors::vector<caors::string>{"value"});
}
} // namespace
