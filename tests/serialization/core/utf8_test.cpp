// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/json/field_reader.h"
#include "caors/serialization/json/field_writer.h"
#include "caors/serialization/messagepack/value.h"
#include "caors/serialization/messagepack/field_writer.h"

#include <catch2/catch_all.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace {

caors::serialization::byte_buffer fixstr(std::string_view bytes) {
  auto result = caors::serialization::make_byte_buffer();
  result.push_back(static_cast<std::byte>(0xA0U + bytes.size()));
  for (const char byte : bytes)
    result.push_back(static_cast<std::byte>(static_cast<unsigned char>(byte)));
  return result;
}

} // namespace

TEST_CASE("serialization - JSON and MessagePack reject malformed UTF-8 text", "[serialization]") {
  using namespace caors::serialization;
  for (const std::string_view bytes :
       {"\x80", "\xC0\xAF", "\xC2", "\xE0\x9F\x80", "\xED\xA0\x80", "\xF0\x8F\xBF\xBF",
        "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xE2\x28\xA1"}) {
    const std::string text = "\"" + std::string(bytes) + "\"";
    CHECK(json::parse(text).failed());
    json::field_reader direct{text};
    caors::containers::string decoded{"unchanged"};
    CHECK(direct.read_string(decoded).failed());
    CHECK(decoded == "unchanged");
    CHECK(messagepack::parse(fixstr(bytes)).failed());
    CHECK_FALSE(caors::data::value::text(bytes));

    json::field_writer json;
    CHECK(json.write_string(bytes).failed());
    REQUIRE(json.write_string("ok").succeeded());
    CHECK(json.text() == R"("ok")");
    messagepack::field_writer packed;
    CHECK(packed.write_string(bytes).failed());
    REQUIRE(packed.write_string("ok").succeeded());
    CHECK(packed.bytes() == fixstr("ok"));
  }
}

TEST_CASE("serialization - format writers and readers preserve UTF-8 boundary scalars",
          "[serialization]") {
  using namespace caors::serialization;
  using namespace std::string_view_literals;
  const auto bytes = "\0\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xED\x9F\xBF"
                     "\xEE\x80\x80\xEF\xBF\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"sv;
  json::field_writer json;
  REQUIRE(json.write_string(bytes).succeeded());
  const auto dom = json::parse(json.text());
  REQUIRE(dom.succeeded());
  CHECK(*dom->as_string() == bytes);
  caors::containers::string decoded;
  json::field_reader direct{json.text()};
  REQUIRE(direct.read_string(decoded).succeeded());
  CHECK(decoded == bytes);

  const auto packed = messagepack::encode_plain(caors::data::value::text(bytes).value());
  REQUIRE(packed.succeeded());
  CHECK(*packed == fixstr(bytes));
  const auto unpacked = messagepack::parse(*packed);
  REQUIRE(unpacked.succeeded());
  CHECK(*unpacked->as_string() == bytes);
}

TEST_CASE("serialization - rejected text leaves the writer field available", "[serialization]") {
  using namespace caors::serialization;
  const std::string invalid_object = "{\"\x80\":null}";
  CHECK(json::parse(invalid_object).failed());
  json::field_reader reader{invalid_object};
  CHECK(reader.begin_object().failed());
  auto invalid_map = make_byte_buffer();
  invalid_map.push_back(std::byte{0x81});
  invalid_map.append(fixstr("\x80").view());
  invalid_map.push_back(std::byte{0xC0});
  CHECK(messagepack::parse(invalid_map).failed());
  json::field_writer json;
  messagepack::field_writer packed;
  field_schema field{};
  for (field_writer* output :
       {static_cast<field_writer*>(&json), static_cast<field_writer*>(&packed)}) {
    REQUIRE(output->begin_object().succeeded());
    field.field_name = caors::string_name{"first"};
    REQUIRE(output->begin_field(field).succeeded());
    REQUIRE(output->write_null().succeeded());
    REQUIRE(output->end_field().succeeded());
    field.field_name = caors::string_name{"\x80"};
    CHECK(output->begin_field(field).failed());
    field.field_name = caors::string_name{"second"};
    REQUIRE(output->begin_field(field).succeeded());
    CHECK(output->write_string("\x80").failed());
    REQUIRE(output->write_string("ok").succeeded());
    REQUIRE(output->end_field().succeeded());
    REQUIRE(output->end_object().succeeded());
  }
  CHECK(json.text() == R"({"first":null,"second":"ok"})");
  const auto expected = json::parse(json.text());
  REQUIRE(expected.succeeded());
  const auto encoded = messagepack::encode_plain(*expected);
  REQUIRE(encoded.succeeded());
  CHECK(packed.bytes() == *encoded);
}

TEST_CASE("serialization - failed MessagePack encoding releases the partial buffer",
          "[serialization]") {
  using namespace caors::serialization;
  const std::array elements{
      caors::data::sequence_element{{}, caors::data::value::text("prefix").value()},
      caors::data::sequence_element{
          {}, caors::data::value::sequence(caors::data::sequence_mode::identified, {}).value()}};
  auto value =
      caors::data::value::sequence(caors::data::sequence_mode::positional, elements).value();
  caors::tracking_resource resource;
  const auto encoded = messagepack::encode_plain(value, &resource);
  REQUIRE(encoded.failed());
  CHECK(encoded.error() == caors::serialization::errc::unsupported);
  CHECK(resource.statistics().peak_bytes_in_use > 0);
  CHECK(resource.statistics().bytes_in_use == 0);
}

TEST_CASE("JSON 类型化读取不会驻留输入字段名", "[serialization]") {
  using caors::identity::string_name;
  constexpr std::string_view unknown = "caors.test.transient.input.member";
  REQUIRE_FALSE(string_name::find(unknown));
  caors::serialization::field_schema field{};
  field.field_name = string_name::intern("known");
  caors::serialization::json::field_reader reader{
      R"({"caors.test.transient.input.member":0,"kn\u006fwn":17})"};
  REQUIRE(reader.begin_object(1).succeeded());
  REQUIRE(reader.begin_field(field).succeeded());
  std::int64_t number{};
  REQUIRE(reader.read_i64(number).succeeded());
  CHECK(number == 17);
  REQUIRE(reader.end_field().succeeded());
  REQUIRE(reader.end_object().succeeded());
  CHECK_FALSE(string_name::find(unknown));
}

TEST_CASE("JSON 重复字段按解码文本比较，未驻留的键仍可区分", "[serialization]") {
  using namespace caors::serialization;
  json::options options{};
  options.duplicate_key_policy = json::duplicate_key_policy::reject;
  json::field_reader distinct{R"({"caors.input.aaa":0,"caors.input.bbb":1})", options};
  REQUIRE(distinct.begin_object(4).succeeded());
  CHECK(distinct.field_name_at(2).error() == caors::serialization::errc::not_found);
  CHECK(distinct.end_object().succeeded());
  json::field_reader duplicate{R"({"caors.input.aaa":0,"caors.input.aa\u0061":1})", options};
  CHECK(duplicate.begin_object() == caors::serialization::errc::duplicate_name);
  CHECK_FALSE(caors::string_name::find("caors.input.aaa"));
  CHECK_FALSE(caors::string_name::find("caors.input.bbb"));
}
