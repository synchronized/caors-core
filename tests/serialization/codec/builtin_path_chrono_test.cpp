// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_builtin_path_chrono_codec_serialization_built_in_codecs_roundtrip_chrono_values_as_integers_test.cpp

#include "serialization_builtin_path_chrono_codec_test_support.h"

#include "caors/base/clock.h"
#include "caors/serialization/dom_reader.h"

#include <limits>
#include <type_traits>

static_assert(std::is_same_v<caors::base::steady_clock, std::chrono::steady_clock>);
static_assert(caors::base::steady_clock::is_steady);
static_assert(std::is_same_v<caors::base::system_clock, std::chrono::system_clock>);

TEST_CASE("serialization - epoch milliseconds must fit the system clock", "[serialization]") {
  using clock = caors::base::system_clock;
  using unit = std::chrono::milliseconds;
  clock::time_point value{};
  const auto read = [&](std::int64_t count) {
    const auto stored = caors::core::value(count);
    caors::serialization::value_reader reader{stored};
    return caors::serialization::codec_traits<clock::time_point>::read(reader, value);
  };
  constexpr auto first = std::chrono::duration_cast<unit>(clock::duration::min()).count();
  constexpr auto last = std::chrono::duration_cast<unit>(clock::duration::max()).count();
  for (auto count : {first, last}) {
    REQUIRE(read(count).succeeded());
    CHECK(value.time_since_epoch() == unit{count});
  }
  const auto original = value;
  if constexpr (first > std::numeric_limits<std::int64_t>::min()) {
    CHECK(read(first - 1) == caors::serialization::errc::invalid_argument);
    CHECK(value == original);
  }
  if constexpr (last < std::numeric_limits<std::int64_t>::max()) {
    CHECK(read(last + 1) == caors::serialization::errc::invalid_argument);
    CHECK(value == original);
  }
}

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::builtin_path_chrono;
TEST_CASE("serialization - built in codecs roundtrip chrono values as integers",
          "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<codec_chrono_actor>("caors.test.serialization.codec_chrono_actor")
          .meta()
          .property("timeout", &codec_chrono_actor::timeout)
          .property("timestamp", &codec_chrono_actor::timestamp)
          .serialization()
          .commit()));

  codec_chrono_actor actor{
      std::chrono::milliseconds{2500},
      std::chrono::system_clock::time_point{std::chrono::milliseconds{1700000000123}},
  };

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"timeout":2500,"timestamp":1700000000123})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* timeout = value->find_field("timeout");
  const caors::core::record_field* timestamp = value->find_field("timestamp");
  REQUIRE(timeout != nullptr);
  REQUIRE(timestamp != nullptr);
  REQUIRE(timeout->content.get_if<std::int64_t>() != nullptr);
  REQUIRE(timestamp->content.get_if<std::int64_t>() != nullptr);
  CHECK(*timeout->content.get_if<std::int64_t>() == 2500);
  CHECK(*timestamp->content.get_if<std::int64_t>() == 1700000000123);

  codec_chrono_actor decoded{};
  caors::serialization::json_reader input{R"({"timeout":125,"timestamp":1700000000456})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(decoded.timeout == std::chrono::milliseconds{125});
  CHECK(decoded.timestamp.time_since_epoch() == std::chrono::milliseconds{1700000000456});
}

// 原测试文件：serialization_builtin_path_chrono_codec_serialization_built_in_codecs_roundtrip_filesystem_paths_as_strings_test.cpp

#include "serialization_builtin_path_chrono_codec_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::builtin_path_chrono;
TEST_CASE("serialization - built in codecs roundtrip filesystem paths as strings",
          "[serialization]") {
  require_serializable_property_type<codec_path_actor>("caors.test.serialization.codec_path_actor",
                                                       "path", &codec_path_actor::path);

  codec_path_actor actor{std::filesystem::path{"assets/textures/albedo.png"}};

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"path":"assets/textures/albedo.png"})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* path = value->find_field("path");
  REQUIRE(path != nullptr);
  REQUIRE(path->content.as_string() != nullptr);
  CHECK(*path->content.as_string() == "assets/textures/albedo.png");

  codec_path_actor decoded{};
  caors::serialization::json_reader input{R"({"path":"levels/start.scene"})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(decoded.path.generic_string() == "levels/start.scene");
}

// 原测试文件：serialization_builtin_path_chrono_codec_serialization_built_in_codecs_survive_late_meta_type_registration_test.cpp

#include "serialization_builtin_path_chrono_codec_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::builtin_path_chrono;
TEST_CASE("serialization - built in codecs survive late meta type registration",
          "[serialization]") {
  const std::optional<caors::guid> id = caors::guid::parse("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  REQUIRE(id.has_value());

  const caors::serialization::codec_capability seconds_codec =
      caors::serialization::codec_of<std::chrono::seconds>();
  REQUIRE(seconds_codec);
  CHECK(seconds_codec.type() == caors::meta::id_of<std::chrono::seconds>());
  CHECK(seconds_codec.can_write());
  CHECK(seconds_codec.can_read());
  CHECK(seconds_codec.can_make_value());
  CHECK(caors::serialization::find_codec(caors::meta::resolve<std::chrono::seconds>()));
  CHECK_FALSE(caors::meta::find<std::chrono::seconds>());

  const caors::serialization::value_result probe =
      caors::serialization::to_value(caors::any::from(*id));
  REQUIRE(probe.succeeded());
  CHECK_FALSE(caors::meta::find<std::chrono::seconds>());

  REQUIRE(registration_result_ok(
      caors::registration::type_<std::chrono::seconds>("std.chrono.seconds").commit()));
  require_serializable_property_type<late_builtin_codec_actor>(
      "caors.test.serialization.late_builtin_codec_actor", "timeout",
      &late_builtin_codec_actor::timeout);

  const late_builtin_codec_actor actor{std::chrono::seconds{42}};
  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);

  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"timeout":42})");

  late_builtin_codec_actor decoded{};
  caors::serialization::json_reader input{R"({"timeout":7})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(decoded.timeout == std::chrono::seconds{7});
}
