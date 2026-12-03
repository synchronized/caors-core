// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/memory/tracking.h"
#include "caors/serialization/error.h"

#include <limits>

using namespace caors::tests::serialization;

namespace caors::tests::serialization::api {

struct context_codec_value {
  int value = 0;
};

struct context_local_actor {
  int value = 0;
};

[[nodiscard]] std::int64_t context_offset(const caors::serialization::context& context) noexcept {
  return static_cast<std::int64_t>(context.config.fields.schema_version) * 100;
}

} // namespace caors::tests::serialization::api

namespace caors::serialization {

template <> struct codec_traits<caors::tests::serialization::api::context_codec_value> {
  using value_type = caors::tests::serialization::api::context_codec_value;

  static constexpr bool can_write = true;
  static constexpr bool can_read = true;
  static constexpr bool can_make_value = true;

  [[nodiscard]] static error write(const serialization::context& context, field_writer& writer,
                                   const value_type& value) {
    return writer.write_i64(static_cast<std::int64_t>(value.value) +
                            caors::tests::serialization::api::context_offset(context));
  }

  [[nodiscard]] static error read(const serialization::context& context, field_reader& reader,
                                  value_type& value) {
    std::int64_t decoded = 0;
    error status = reader.read_i64(decoded);
    if (status) {
      std::uint64_t unsigned_decoded = 0;
      status = reader.read_u64(unsigned_decoded);
      if (status) {
        return status;
      }

      if (unsigned_decoded > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return {caors::serialization::errc::invalid_argument};
      }

      decoded = static_cast<std::int64_t>(unsigned_decoded);
    }

    value.value =
        static_cast<int>(decoded - caors::tests::serialization::api::context_offset(context));
    return {};
  }

  [[nodiscard]] static result<core::value> make_value(const serialization::context& context,
                                                      const value_type& value) {
    return core::value(static_cast<std::int64_t>(value.value) +
                       caors::tests::serialization::api::context_offset(context));
  }
};

} // namespace caors::serialization

namespace {

TEST_CASE("显式位置 Codec 把调用方版本传入元素的静态 Codec", "[serialization]") {
  using namespace caors::tests::serialization::api;
  namespace ser = caors::serialization;
  using row = std::tuple<context_codec_value>;
  caors::meta::registry registry;
  caors::meta::context types{registry};
  REQUIRE_FALSE(
      caors::registration::type_<context_codec_value>(types, "test.context_codec_value").commit());
  REQUIRE_FALSE(caors::registration::type_<row>(types, "test.context_codec_row")
                    .meta()
                    .capability(ser::positional_codec())
                    .commit());
  const auto type = caors::meta::find<row>(types);
  const auto codec = ser::find_codec(type);
  REQUIRE(codec);
  ser::context context{};
  context.type_context = &types;
  context.config.fields.schema_version = 5;
  const row source{context_codec_value{7}};
  const auto bound = codec.bind(caors::meta::any_ref::from(type, &source));
  auto value = bound.make_value(context);
  REQUIRE(value);
  REQUIRE(value->as_sequence());
  REQUIRE(value->as_sequence()->elements.size() == 1);
  CHECK(value->as_sequence()->elements.front().content == caors::core::value{507});
  ser::json_field_writer writer;
  REQUIRE(bound.write(context, writer).succeeded());
  CHECK(writer.text() == "[507]");

  row decoded{};
  auto target = codec.bind(caors::meta::make_any_ref(type, decoded));
  ser::json_reader json{"[512]"};
  REQUIRE(target.read(context, json).succeeded());
  CHECK(std::get<0>(decoded).value == 12);
  context.config.fields.schema_version = 4;
  ser::field_value_reader dom{*value};
  REQUIRE(target.read(context, dom).succeeded());
  CHECK(std::get<0>(decoded).value == 107);
}

TEST_CASE("冻结 Plan 的 JSON 和逻辑读入在暂存作用域结束后保留结果", "[serialization][memory]") {
  using caors::tests::serialization::api::context_local_actor;
  namespace ser = caors::serialization;
  auto [plans, type] = single_field_plans<context_local_actor, &context_local_actor::value>(
      caors::guid::literal("ccacdfb8-8ead-4b3c-b104-dd75063bb95e"), "value");
  const auto plan = plans.find(type).value();
  const context_local_actor source{507};
  context_local_actor target{};
  caors::tracking_resource upstream{&caors::get_system_memory_resource()};
  caors::string json;
  {
    caors::stack_resource scratch{64, &upstream};
    ser::execution_options options{.scratch_resource = &scratch};
    {
      caors::stack_scope scope{scratch};
      auto written = caors::to_json(plan, source, options);
      REQUIRE(written);
      json = std::move(*written);
    }
    {
      caors::stack_scope scope{scratch};
      auto reader = ser::open_json_reader(plan, json, options);
      REQUIRE(reader);
      REQUIRE(
          plan.restore_into(caors::meta::make_any_ref(type, target), (*reader)->root(), options));
    }
    {
      caors::stack_scope scope{scratch};
      CHECK_FALSE(caors::read_json_from(plan, target, R"({"value":)", options));
    }
    CHECK(scratch.statistics().peak_bytes_in_use > 0);
    CHECK(scratch.statistics().bytes_in_use == 0);
    CHECK(scratch.statistics().mark_count == scratch.statistics().rewind_count);
  }
  CHECK(json == R"({"value":507})");
  CHECK(target.value == 507);
  CHECK(upstream.statistics().bytes_in_use == 0);
}

TEST_CASE("同一 C++ 类型在不同注册代使用各自冻结的字段名", "[serialization]") {
  using caors::tests::serialization::api::context_local_actor;
  namespace ser = caors::serialization;
  constexpr auto id = caors::guid::literal("ccacdfb8-8ead-4b3c-b104-dd75063bb95e");
  auto [local_plans, local_type] =
      single_field_plans<context_local_actor, &context_local_actor::value>(id, "local");
  auto [other_plans, other_type] =
      single_field_plans<context_local_actor, &context_local_actor::value>(id, "other");
  const auto local = local_plans.find(local_type).value();
  const auto other = other_plans.find(other_type).value();
  context_local_actor actor{42};
  const auto json = caors::to_json(local, actor);
  REQUIRE(json);
  CHECK(*json == R"({"local":42})");
  const auto foreign = local.capture(caors::meta::make_any_ref(other_type, actor));
  REQUIRE_FALSE(foreign);
  CHECK(foreign.error().cause == ser::errc::invalid_type);
  context_local_actor restored{};
  CHECK_FALSE(caors::read_json_from(other, restored, *json));
  CHECK(restored.value == 0);
  REQUIRE(caors::read_json_from(local, restored, *json));
  CHECK(restored.value == 42);
  REQUIRE(caors::read_json_from(other, restored, R"({"other":9})"));
  CHECK(restored.value == 9);
}
} // namespace
