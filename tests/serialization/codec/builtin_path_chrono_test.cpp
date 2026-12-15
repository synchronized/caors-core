// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json.h"
#include "serialization_test_support.h"

#include "caors/base/clock.h"

#include <limits>
#include <type_traits>

static_assert(std::is_same_v<caors::steady_clock, std::chrono::steady_clock>);
static_assert(caors::steady_clock::is_steady);
static_assert(std::is_same_v<caors::system_clock, std::chrono::system_clock>);

using namespace caors;
namespace ser = caors::serialization;
using namespace caors::tests::serialization;

namespace {
struct standard_records {
  meta::registry_ref registry;
  ser::plan_set_ref plans;
};

standard_records freeze_standard_records() {
  meta::registry_builder types;
  auto add_codec = [&]<typename T>(guid id) {
    REQUIRE(types.type<T>(caors::stable_type_id{id})
                .capability(ser::cap::codec::of<T>())
                .commit()
                .ok());
  };
  add_codec.operator()<std::chrono::milliseconds>(
      guid::literal("fc270697-1d71-41e8-b6ad-f0a20ec07834"));
  add_codec.operator()<caors::system_clock::time_point>(
      guid::literal("afd6dd8b-4782-4f74-9ba0-61c589e5d7f0"));
  add_codec.operator()<std::filesystem::path>(
      guid::literal("a0d04c14-666e-4070-bc92-953cac4ba9c6"));
  REQUIRE(types
              .type<codec_chrono_actor>(
                  caors::stable_type_id::literal("69d08f2b-029a-414d-9237-4c3cc10338fe"))
              .property<&codec_chrono_actor::timeout>("timeout")
              .property<&codec_chrono_actor::timestamp>("timestamp")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types
              .type<codec_path_actor>(
                  caors::stable_type_id::literal("2f664dc9-19fd-43ca-a7ec-5c90480c2a78"))
              .property<&codec_path_actor::path>("path")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  REQUIRE(plans.add_root<codec_chrono_actor>(operations).ok());
  REQUIRE(plans.add_root<codec_path_actor>(operations).ok());
  REQUIRE(plans.add_root<caors::system_clock::time_point>(operations).ok());
  return {registry, plans.build().value()};
}
} // namespace

TEST_CASE("serialization - epoch milliseconds must fit the system clock", "[serialization]") {
  using clock = caors::system_clock;
  using unit = std::chrono::milliseconds;
  clock::time_point value{};
  const auto frozen = freeze_standard_records();
  const auto native = frozen.registry.resolve<clock::time_point>();
  const auto plan = frozen.plans.find(native).value();
  const auto read = [&](std::int64_t count) {
    return plan.restore_into(meta::make_any_ref(native, value), caors::value{count});
  };
  constexpr auto first = std::chrono::duration_cast<unit>(clock::duration::min()).count();
  constexpr auto last = std::chrono::duration_cast<unit>(clock::duration::max()).count();
  for (auto count : {first, last}) {
    REQUIRE(read(count).ok());
    CHECK(value.time_since_epoch() == unit{count});
  }
  const auto original = value;
  if constexpr (first > std::numeric_limits<std::int64_t>::min()) {
    CHECK(read(first - 1).error().cause == caors::serialization::errc::invalid_argument);
    CHECK(value == original);
  }
  if constexpr (last < std::numeric_limits<std::int64_t>::max()) {
    CHECK(read(last + 1).error().cause == caors::serialization::errc::invalid_argument);
    CHECK(value == original);
  }
}

TEST_CASE("serialization - built in codecs roundtrip chrono values as integers",
          "[serialization]") {
  const auto frozen = freeze_standard_records();
  const auto type = frozen.registry.resolve<codec_chrono_actor>();
  const auto plan = frozen.plans.find(type).value();

  codec_chrono_actor actor{
      std::chrono::milliseconds{2500},
      std::chrono::system_clock::time_point{std::chrono::milliseconds{1700000000123}},
  };

  const auto text = ser::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(text.value() == R"({"timeout":2500,"timestamp":1700000000123})");

  const auto value = plan.capture(meta::make_any_ref(type, actor));
  REQUIRE(value.ok());
  const caors::record_field* timeout = value->find_field("timeout");
  const caors::record_field* timestamp = value->find_field("timestamp");
  REQUIRE(timeout != nullptr);
  REQUIRE(timestamp != nullptr);
  REQUIRE(timeout->content.get_if<std::int64_t>() != nullptr);
  REQUIRE(timestamp->content.get_if<std::int64_t>() != nullptr);
  CHECK(*timeout->content.get_if<std::int64_t>() == 2500);
  CHECK(*timestamp->content.get_if<std::int64_t>() == 1700000000123);

  codec_chrono_actor decoded{};
  const auto result =
      ser::json::restore_into(plan, decoded, R"({"timeout":125,"timestamp":1700000000456})");

  REQUIRE(result.ok());
  CHECK(decoded.timeout == std::chrono::milliseconds{125});
  CHECK(decoded.timestamp.time_since_epoch() == std::chrono::milliseconds{1700000000456});
}

TEST_CASE("serialization - built in codecs roundtrip filesystem paths as strings",
          "[serialization]") {
  const auto frozen = freeze_standard_records();
  const auto type = frozen.registry.resolve<codec_path_actor>();
  const auto plan = frozen.plans.find(type).value();

  codec_path_actor actor{std::filesystem::path{"assets/textures/albedo.png"}};

  const auto text = ser::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(text.value() == R"({"path":"assets/textures/albedo.png"})");

  const auto value = plan.capture(meta::make_any_ref(type, actor));
  REQUIRE(value.ok());
  const caors::record_field* path = value->find_field("path");
  REQUIRE(path != nullptr);
  REQUIRE(path->content.as_string() != nullptr);
  CHECK(*path->content.as_string() == "assets/textures/albedo.png");

  codec_path_actor decoded{};
  const auto result = ser::json::restore_into(plan, decoded, R"({"path":"levels/start.scene"})");

  REQUIRE(result.ok());
  CHECK(decoded.path.generic_string() == "levels/start.scene");
}

TEST_CASE("标准 Codec 由注册代显式选择", "[serialization][codec]") {
  using seconds = std::chrono::seconds;
  meta::registry_builder types;
  auto unbound = meta::registry_builder{}.build().value();
  CHECK_FALSE(unbound.resolve<seconds>().capability<ser::cap::codec>());
  REQUIRE(
      types.type<seconds>(caors::stable_type_id::literal("71400b94-a3a7-490f-87b8-a276686b107a"))
          .capability(ser::cap::codec::of<seconds>())
          .commit()
          .ok());
  const auto bound = types.build().value();
  REQUIRE(bound.resolve<seconds>().capability<ser::cap::codec>());
  CHECK_FALSE(unbound.resolve<seconds>().capability<ser::cap::codec>());
}
