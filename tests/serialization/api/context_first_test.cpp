// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/serialization/error.h"
#include "serialization_test_support.h"

#include <limits>

using namespace caors::tests::serialization;

namespace caors::tests::serialization::api {

struct context_codec_value {
  int value = 0;
};

struct context_codec_actor {
  context_codec_value value{};
};

struct context_local_actor {
  int value = 0;
};

[[nodiscard]] std::int64_t context_offset(const caors::serialization::context& context) noexcept {
  return static_cast<std::int64_t>(context.config.fields.schema_version) * 100;
}

void require_context_codec_metadata() {
  REQUIRE(registration_result_ok(caors::registration::type_<context_codec_value>(
                                     "caors.test.serialization.api.context_codec_value")
                                     .commit()));
  require_serializable_property_type<context_codec_actor>(
      "caors.test.serialization.api.context_codec_actor", "value", &context_codec_actor::value);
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

TEST_CASE("serialization - public context overloads are context-first", "[serialization]") {
  using namespace caors::tests::serialization::api;

  require_context_codec_metadata();

  caors::serialization::context context{};
  context.config.fields.schema_version = 5;

  const context_codec_actor actor{{7}};

  caors::serialization::value_result value = caors::to_value(context, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* member = value->find_field("value");
  REQUIRE(member != nullptr);
  REQUIRE(member->content.get_if<std::int64_t>() != nullptr);
  CHECK(*member->content.get_if<std::int64_t>() == 507);

  caors::serialization::json_field_writer writer;
  REQUIRE(caors::serialize(context, actor, writer).succeeded());
  CHECK(writer.text() == R"({"value":507})");

  context_codec_actor decoded{};
  caors::serialization::json_reader input{R"({"value":512})"};
  REQUIRE(caors::deserialize(context, decoded, input).succeeded());
  CHECK(decoded.value.value == 12);

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "value",
      caors::core::value(std::int64_t{515}),
  });

  context_codec_actor decoded_from_dom{};
  const auto dom_value = caors::core::value::record({}, members).value();
  caors::serialization::field_value_reader dom_reader{dom_value};
  REQUIRE(caors::deserialize(context, decoded_from_dom, dom_reader).succeeded());
  CHECK(decoded_from_dom.value.value == 15);
}

TEST_CASE("serialization - JSON and DOM backend frames use context temporary resource",
          "[serialization][memory]") {
  using namespace caors::tests::serialization::api;

  require_context_codec_metadata();
  caors::tracking_resource tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary{64, &tracking};
  caors::serialization::context context{};
  context.config.fields.schema_version = 5;
  context.resolvers.memory.scratch_resource = &temporary;

  const context_codec_actor source{{7}};
  caors::string json;
  {
    caors::stack_scope scope{temporary};
    caors::serialization::json_field_writer writer{json, {}, &temporary};
    REQUIRE(caors::serialize(context, source, writer).succeeded());
    CHECK(temporary.statistics().bytes_in_use > 0);
  }
  CHECK(json == R"({"value":507})");

  context_codec_actor from_json{};
  {
    caors::stack_scope scope{temporary};
    caors::serialization::json_reader reader{json, {}, &temporary};
    REQUIRE(caors::deserialize(context, from_json, reader).succeeded());
    CHECK(temporary.statistics().bytes_in_use > 0);
  }
  CHECK(from_json.value.value == 7);

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{"value", caors::core::value(std::int64_t{509})});
  context_codec_actor from_dom{};
  const auto dom_value = caors::core::value::record({}, members).value();
  {
    caors::stack_scope scope{temporary};
    caors::serialization::field_value_reader dom_reader{dom_value, &temporary};
    REQUIRE(caors::deserialize(context, from_dom, dom_reader).succeeded());
  }
  CHECK(from_dom.value.value == 9);

  context_codec_actor invalid{};
  {
    caors::stack_scope scope{temporary};
    caors::serialization::json_reader reader{R"({"value":)", {}, &temporary};
    CHECK(caors::deserialize(context, invalid, reader).failed());
  }

  CHECK(temporary.statistics().bytes_in_use == 0);
  CHECK(temporary.active_scope_count() == 0);
  CHECK(temporary.statistics().mark_count >= 4);
  CHECK(temporary.statistics().mark_count == temporary.statistics().rewind_count);
  temporary.reset();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("serialization - context can use an explicit type context", "[serialization]") {
  using namespace caors::tests::serialization::api;

  caors::meta::registry registry;
  caors::meta::context type_context{registry};

  REQUIRE(
      registration_result_ok(caors::registration::type_<context_local_actor>(
                                 type_context, "caors.test.serialization.api.context_local_actor")
                                 .meta()
                                 .property("value", &context_local_actor::value)
                                 .serialization()
                                 .commit()));

  const caors::meta::type local_type = caors::meta::find<context_local_actor>(type_context);
  REQUIRE(local_type.valid());
  CHECK(caors::serialization::contains(local_type));
  CHECK(local_type.metadata().find<caors::serialization::record>());
  CHECK(caors::serialization::size(type_context) == 1);

  const context_local_actor actor{42};
  caors::serialization::json_field_writer writer;
  CHECK(caors::serialize(actor, writer) == caors::serialization::errc::missing_type);

  caors::serialization::context context{};
  context.type_context = &type_context;

  REQUIRE(caors::serialize(context, actor, writer).succeeded());
  CHECK(writer.text() == R"({"value":42})");

  context_local_actor decoded{};
  caors::serialization::json_reader input{writer.text()};
  REQUIRE(caors::deserialize(context, decoded, input).succeeded());
  CHECK(decoded.value == 42);
}

} // namespace
