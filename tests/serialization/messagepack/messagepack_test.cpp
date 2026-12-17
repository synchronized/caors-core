// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/arena_resource.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack/field_writer.h"
#include "immutable_value_test_support.h"

#include "caors/data/builder.h"

#include "actor_plan_test_support.h"
#include "caors/memory.h"
#include "caors/serialization/error.h"
#include "caors/serialization/messagepack.h"

#include <catch2/catch_all.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace caors::tests::serialization;

[[nodiscard]] std::uint8_t byte_at(const caors::serialization::byte_buffer& bytes,
                                   std::size_t index) {
  return std::to_integer<std::uint8_t>(bytes[index]);
}

namespace ser = caors::serialization;

using entry = decltype(tuple_actor::entry);

struct entry_codec {
  static caors::error write(ser::writer& out, const entry& data) {
    const auto& [id, name, weight] = data;
    if (auto error = out.begin_sequence(caors::sequence_mode::positional, 3); error.failed())
      return error;
    if (auto error = out.write_i64(id); error.failed())
      return error;
    if (auto error = out.write_string(name); error.failed())
      return error;
    if (auto error = out.write_f32(weight); error.failed())
      return error;
    return out.end_sequence();
  }

  static caors::error restore_into(ser::reader_node in, entry& data) {
    if (in.sequence_mode() != caors::sequence_mode::positional || in.size() != 3)
      return ser::errc::invalid_type;
    const auto* id = in.at(0)->get_if<std::int64_t>();
    const auto name = in.at(1)->string();
    const auto* weight = in.at(2)->get_if<float>();
    if (!id || !std::in_range<int>(*id) || !name || !weight)
      return ser::errc::invalid_type;
    data = {static_cast<int>(*id), caors::string{*name}, *weight};
    return {};
  }
};

} // namespace

TEST_CASE("普通 MessagePack 按键序写出整数集合", "[serialization][messagepack]") {
  const caors::value elements[]{caors::value{2u}, caors::value{1u}};
  const auto bytes =
      caors::serialization::messagepack::encode_plain(caors::value::set(elements).value());
  REQUIRE(bytes);
  REQUIRE(bytes->size() == 3);
  CHECK(byte_at(*bytes, 0) == 0x92);
  CHECK(byte_at(*bytes, 1) == 1);
  CHECK(byte_at(*bytes, 2) == 2);
  const auto parsed = caors::serialization::messagepack::parse(bytes->view());
  REQUIRE(parsed);
  REQUIRE(parsed->as_sequence());
  CHECK(parsed->as_sequence()->mode == caors::sequence_mode::positional);
  const caors::value ids[]{caors::value{caors::guid::nil()}};
  CHECK_FALSE(caors::serialization::messagepack::encode_plain(caors::value::set(ids).value()));
}

TEST_CASE("serialization - MessagePack encodes scalar values with standard markers",
          "[serialization][messagepack]") {
  const caors::serialization::byte_buffer_result positive =
      caors::serialization::messagepack::encode_plain(caors::value(std::uint64_t{128}));
  REQUIRE(positive.ok());
  REQUIRE(positive->size() == 2);
  CHECK(byte_at(positive.value(), 0) == 0xCC);
  CHECK(byte_at(positive.value(), 1) == 0x80);

  const caors::serialization::byte_buffer_result negative =
      caors::serialization::messagepack::encode_plain(caors::value(std::int64_t{-33}));
  REQUIRE(negative.ok());
  REQUIRE(negative->size() == 2);
  CHECK(byte_at(negative.value(), 0) == 0xD0);
  CHECK(byte_at(negative.value(), 1) == 0xDF);

  const caors::serialization::byte_buffer_result floating =
      caors::serialization::messagepack::encode_plain(caors::value(1.0));
  REQUIRE(floating.ok());
  REQUIRE(floating->size() == 9);
  CHECK(byte_at(floating.value(), 0) == 0xCB);
  CHECK(byte_at(floating.value(), 1) == 0x3F);
  CHECK(byte_at(floating.value(), 2) == 0xF0);
}

TEST_CASE("MessagePack 游标保留多字节整数的符号和两种浮点位宽", "[serialization][messagepack]") {
  auto decode = [](std::initializer_list<std::uint8_t> bytes) {
    return caors::serialization::messagepack::parse(
               std::as_bytes(std::span{bytes.begin(), bytes.size()}))
        .value();
  };
  CHECK(*decode({0xd0, 0x80}).get_if<std::int64_t>() == -128);
  CHECK(*decode({0xd1, 0x80, 0x00}).get_if<std::int64_t>() == -32768);
  CHECK(*decode({0xd2, 0x80, 0, 0, 0}).get_if<std::int64_t>() ==
        (std::numeric_limits<std::int32_t>::min)());
  CHECK(*decode({0xd3, 0x80, 0, 0, 0, 0, 0, 0, 0}).get_if<std::int64_t>() ==
        (std::numeric_limits<std::int64_t>::min)());
  CHECK(*decode({0xcd, 0xff, 0xff}).get_if<std::uint64_t>() == 65535);
  CHECK(*decode({0xce, 0xff, 0xff, 0xff, 0xff}).get_if<std::uint64_t>() == UINT32_MAX);
  CHECK(*decode({0xca, 0xbf, 0xc0, 0, 0}).get_if<double>() == -1.5);
  CHECK(*decode({0xcb, 0xbf, 0xf8, 0, 0, 0, 0, 0, 0}).get_if<double>() == -1.5);
}

TEST_CASE("serialization - MessagePack DOM round trips nested values",
          "[serialization][messagepack]") {
  caors::record_builder root_builder;
  REQUIRE(root_builder.insert("enabled", caors::value(true)));

  caors::sequence_builder values_builder{caors::sequence_mode::positional};
  REQUIRE(values_builder.append({{}, caors::value(std::int64_t{-7})}));
  REQUIRE(values_builder.append({{}, caors::value(std::uint64_t{500})}));
  REQUIRE(values_builder.append({{}, caors::value::text("text").value()}));
  auto values = std::move(values_builder).build().value();
  REQUIRE(root_builder.insert("values", std::move(values)));
  auto root = std::move(root_builder).build().value();

  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::messagepack::encode_plain(root);
  REQUIRE(encoded.ok());

  const caors::serialization::value_result decoded =
      caors::serialization::messagepack::parse(encoded.value());
  REQUIRE(decoded.ok());
  REQUIRE(decoded->as_record());
  const caors::value* enabled = test_field_value(*decoded, "enabled");
  REQUIRE(enabled != nullptr);
  CHECK(enabled->get_if<bool>());
  CHECK(*enabled->get_if<bool>());
  const caors::value* decoded_values = test_field_value(*decoded, "values");
  REQUIRE(decoded_values != nullptr);
  REQUIRE(decoded_values->as_sequence());
  REQUIRE(decoded_values->as_sequence()->elements.size() == 3);
  CHECK(*decoded_values->as_sequence()->elements[0].content.get_if<std::int64_t>() == -7);
  CHECK(*decoded_values->as_sequence()->elements[1].content.get_if<std::uint64_t>() == 500);
  REQUIRE(decoded_values->as_sequence()->elements[2].content.as_string());
  CHECK(*decoded_values->as_sequence()->elements[2].content.as_string() == "text");
}

TEST_CASE("MessagePack 记录在释放暂存资源后仍拥有字符串", "[serialization]") {
  const std::array data{std::byte{0x81}, std::byte{0xa1}, std::byte{'n'}, std::byte{0xa3},
                        std::byte{'A'},  std::byte{'d'},  std::byte{'a'}};
  caors::value stored;
  {
    caors::arena_resource scratch{256};
    auto parsed = caors::serialization::messagepack::parse(data, {}, &scratch);
    REQUIRE(parsed);
    stored = std::move(*parsed);
  }
  const auto* field = stored.find_field("n");
  REQUIRE(field);
  REQUIRE(field->content.as_string());
  CHECK(*field->content.as_string() == "Ada");
}

TEST_CASE("serialization - MessagePack rejects truncated unsupported and trailing input",
          "[serialization][messagepack]") {
  const std::array truncated{std::byte{0xDA}, std::byte{0x00}};
  const caors::serialization::value_result truncated_result =
      caors::serialization::messagepack::parse(truncated);
  CHECK(truncated_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array binary{std::byte{0xC4}, std::byte{0x00}};
  const caors::serialization::value_result binary_result =
      caors::serialization::messagepack::parse(binary);
  CHECK(binary_result.error() == caors::error{caors::serialization::errc::unsupported});

  caors::tracking_resource result_resource{&caors::default_resource()};
  const std::array trailing{std::byte{0x91}, std::byte{0x01}, std::byte{0xC0}};
  const caors::serialization::value_result trailing_result =
      caors::serialization::messagepack::parse(trailing, {}, &result_resource);
  CHECK(trailing_result.error() == caors::error{caors::serialization::errc::invalid_argument});
  CHECK(result_resource.statistics().bytes_in_use == 0);
}

TEST_CASE("serialization - MessagePack enforces parser limits", "[serialization][messagepack]") {
  const std::array nested{std::byte{0x91}, std::byte{0x91}, std::byte{0xC0}};
  caors::serialization::messagepack::options depth_options;
  depth_options.max_parse_depth = 1;
  const caors::serialization::value_result depth_result =
      caors::serialization::messagepack::parse(nested, depth_options);
  CHECK(depth_result.error() == caors::error{caors::serialization::errc::recursion_limit});

  const std::array text{std::byte{0xA2}, std::byte{'o'}, std::byte{'k'}};
  caors::serialization::messagepack::options string_options;
  string_options.max_string_size = 1;
  const caors::serialization::value_result string_result =
      caors::serialization::messagepack::parse(text, string_options);
  CHECK(string_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array array{std::byte{0x92}, std::byte{0xC0}, std::byte{0xC0}};
  caors::serialization::messagepack::options container_options;
  container_options.max_container_size = 1;
  const caors::serialization::value_result array_result =
      caors::serialization::messagepack::parse(array, container_options);
  CHECK(array_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array map{std::byte{0x82}, std::byte{0x01}, std::byte{0xC0}, std::byte{0x02},
                       std::byte{0xC0}};
  const caors::serialization::value_result map_result =
      caors::serialization::messagepack::parse(map, container_options);
  CHECK(map_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  container_options.max_container_size = 2;
  CHECK(caors::serialization::messagepack::parse(array, container_options).ok());
  CHECK(caors::serialization::messagepack::parse(map, container_options).ok());
}

TEST_CASE("普通格式的原生读取和不可变记录均拒绝重复字段", "[serialization][messagepack][json]") {
  auto [plans, type] = actor_plans();
  auto plan = plans.find(type).value();
  const std::array<std::uint8_t, 9> bytes{0x82, 0xa2, 'i', 'd', 7, 0xa2, 'i', 'd', 8};
  const auto input = std::as_bytes(std::span{bytes});
  reader_actor actor{};
  CHECK_FALSE(ser::messagepack::restore_into(plan, actor, input));
  CHECK(actor.id == 0);
  CHECK_FALSE(caors::serialization::messagepack::parse(input));

  constexpr std::string_view json = R"({"id":7,"id":8})";
  CHECK_FALSE(ser::json::restore_into(plan, actor, json));
  CHECK(actor.id == 0);
  const auto ambiguous = caors::serialization::json::parse(json);
  REQUIRE_FALSE(ambiguous);
  CHECK(ambiguous.error() == caors::serialization::errc::duplicate_name);

  const std::array<std::uint8_t, 4> composite_key{0x81, 0x91, 0x01, 0x02};
  CHECK_FALSE(caors::serialization::messagepack::parse(std::as_bytes(std::span{composite_key})));
}

TEST_CASE("serialization - MessagePack temporary storage remains isolated across threads",
          "[serialization][messagepack][memory][stress]") {
  constexpr std::size_t thread_count = 4;
  constexpr std::size_t iteration_count = 128;
  const std::array encoded{std::byte{0x92}, std::byte{0x01}, std::byte{0x02}};
  std::array<caors::arena_resource*, thread_count> resources{};
  std::array<std::thread, thread_count> threads;
  std::barrier ready{static_cast<std::ptrdiff_t>(thread_count)};
  std::atomic<bool> succeeded{true};

  for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
    threads[thread_index] = std::thread{[&, thread_index] {
      resources[thread_index] = &caors::thread_scratch();
      for (std::size_t iteration = 0; iteration < iteration_count; ++iteration) {
        const caors::serialization::value_result decoded =
            caors::serialization::messagepack::parse(encoded);
        if (decoded.failed() || !decoded->as_sequence() ||
            decoded->as_sequence()->elements.size() != 2) {
          succeeded.store(false, std::memory_order_relaxed);
          break;
        }
      }
      ready.arrive_and_wait();
    }};
  }

  for (std::thread& thread : threads) {
    thread.join();
  }

  CHECK(succeeded.load(std::memory_order_relaxed));
  for (std::size_t left = 0; left < resources.size(); ++left) {
    REQUIRE(resources[left] != nullptr);
    for (std::size_t right = left + 1; right < resources.size(); ++right) {
      CHECK(resources[left] != resources[right]);
    }
  }
}

TEST_CASE("serialization - MessagePack releases deep map staging after success and failure",
          "[serialization][messagepack][memory][stress]") {
  constexpr std::size_t depth = 64;
  caors::serialization::byte_buffer encoded;
  encoded.reserve(depth * 3 + 1);
  for (std::size_t index = 0; index < depth; ++index) {
    encoded.push_back(std::byte{0x81});
    encoded.push_back(std::byte{0xA1});
    encoded.push_back(std::byte{'x'});
  }
  encoded.push_back(std::byte{0xC0});

  caors::tracking_resource result_tracking{&caors::default_resource()};
  caors::tracking_resource temporary_tracking{&caors::default_resource()};
  caors::arena_resource temporary{64, &temporary_tracking};
  caors::serialization::messagepack::options options;
  options.max_parse_depth = depth;

  {
    const caors::serialization::value_result decoded =
        caors::serialization::messagepack::parse(encoded, options, &temporary);
    REQUIRE(decoded.ok());
    CHECK(temporary.active_scope_count() == 0);
    CHECK(temporary.statistics().peak_chunk_count > 1);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);
  CHECK(temporary.statistics().bytes_in_use == 0);
  const auto allocated = temporary_tracking.statistics().allocation_count;
  {
    const auto again = caors::serialization::messagepack::parse(encoded, options, &temporary);
    REQUIRE(again.ok());
    CHECK(temporary_tracking.statistics().allocation_count == allocated);
    CHECK(temporary.statistics().bytes_in_use == 0);
  }

  {
    const auto truncated = encoded.view().first(encoded.size() - 1);
    const caors::serialization::value_result decoded =
        caors::serialization::messagepack::parse(truncated, options, &temporary);
    CHECK(decoded.failed());
    CHECK(temporary.active_scope_count() == 0);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);

  temporary.release();
  CHECK(temporary_tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("serialization - MessagePack releases temporary storage for large arrays",
          "[serialization][messagepack][memory][stress]") {
  constexpr std::size_t element_count = 4096;
  caors::serialization::byte_buffer encoded;
  encoded.reserve(element_count + 5);
  encoded.push_back(std::byte{0xDD});
  encoded.push_back(std::byte{0x00});
  encoded.push_back(std::byte{0x00});
  encoded.push_back(std::byte{0x10});
  encoded.push_back(std::byte{0x00});
  encoded.resize(encoded.size() + element_count);

  caors::tracking_resource result_tracking{&caors::default_resource()};
  caors::tracking_resource temporary_tracking{&caors::default_resource()};
  caors::arena_resource temporary{128, &temporary_tracking};

  {
    const caors::serialization::value_result decoded = caors::serialization::messagepack::parse(
        encoded, caors::serialization::messagepack::options{}, &temporary);
    REQUIRE(decoded.ok());
    REQUIRE(decoded->as_sequence());
    CHECK(decoded->as_sequence()->elements.size() == element_count);
    CHECK(temporary.active_scope_count() == 0);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);

  temporary.release();
  CHECK(temporary_tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("普通 MessagePack 保留记录、序列和整数映射键", "[serialization][messagepack]") {
  caors::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::value(std::uint64_t{7})));

  caors::sequence_builder values_builder{caors::sequence_mode::positional};
  REQUIRE(values_builder.append({{}, caors::value(true)}));
  REQUIRE(values_builder.append({{}, caors::value(std::int64_t{-2})}));
  auto values = std::move(values_builder).build().value();
  REQUIRE(root_builder.insert("values", std::move(values)));

  caors::map_builder labels_builder;
  REQUIRE(
      labels_builder.insert(caors::value(std::uint64_t{3}), caors::value::text("three").value()));
  auto labels = std::move(labels_builder).build().value();
  REQUIRE(root_builder.insert("labels", std::move(labels)));
  auto root = std::move(root_builder).build().value();

  const auto bytes = caors::serialization::messagepack::encode_plain(root);
  REQUIRE(bytes);
  REQUIRE_FALSE(bytes->empty());

  const caors::serialization::value_result decoded =
      caors::serialization::messagepack::parse(bytes->view());
  REQUIRE(decoded.ok());
  const caors::value* id = test_field_value(*decoded, "id");
  REQUIRE(id != nullptr);
  CHECK(*id->get_if<std::uint64_t>() == 7);
  const caors::value* decoded_values = test_field_value(*decoded, "values");
  REQUIRE(decoded_values != nullptr);
  REQUIRE(decoded_values->as_sequence());
  CHECK(*decoded_values->as_sequence()->elements[0].content.get_if<bool>());
  CHECK(*decoded_values->as_sequence()->elements[1].content.get_if<std::int64_t>() == -2);
  const caors::value* decoded_labels = test_field_value(*decoded, "labels");
  REQUIRE(decoded_labels != nullptr);
  REQUIRE(decoded_labels->as_map());
  REQUIRE(decoded_labels->as_map()->entries.size() == 1);
  CHECK(*decoded_labels->as_map()->entries[0].key.get_if<std::uint64_t>() == 3);
  CHECK(*decoded_labels->as_map()->entries[0].content.as_string() == "three");
}

TEST_CASE("MessagePack 字段后端可重置后写入新的根", "[serialization][messagepack]") {
  caors::serialization::messagepack::field_writer writer;
  REQUIRE(writer.write_i64(7).ok());
  writer.reset();
  CHECK(writer.bytes().empty());
  REQUIRE(writer.write_null().ok());
  REQUIRE(writer.bytes().size() == 1);
  CHECK(byte_at(writer.bytes(), 0) == 0xC0);
}

TEST_CASE("MessagePack 回填实际字段数并在根完成后发布", "[serialization][messagepack]") {
  namespace ser = caors::serialization;
  ser::byte_buffer output;
  ser::messagepack::field_writer writer{output};
  for (std::size_t count : {15U, 16U, 65535U, 65536U}) {
    writer.reset();
    REQUIRE(writer.begin_array(1).ok());
    REQUIRE(writer.begin_element(0).ok());
    REQUIRE(writer.begin_object().ok());
    bool ok = true;
    for (std::size_t i = 0; i < count && ok; ++i)
      ok = writer.begin_field("f").ok() && writer.write_null().ok() && writer.end_field().ok();
    REQUIRE(ok);
    REQUIRE(writer.end_object().ok());
    REQUIRE(writer.end_element().ok());
    CHECK(output.empty());
    REQUIRE(writer.end_array().ok());
    const std::size_t header = count <= 15 ? 1 : count <= 65535 ? 3 : 5;
    REQUIRE(output.size() == 1 + header + 3 * count);
    CHECK(byte_at(output, 0) == 0x91);
    CHECK(byte_at(output, 1) == (header == 1 ? (0x80U | count) : header == 3 ? 0xdeU : 0xdfU));
    for (std::size_t i = 1; i < header; ++i)
      CHECK(byte_at(output, i + 1) == ((count >> ((header - i - 1) * 8)) & 0xff));
    CHECK(byte_at(output, header + 1) == 0xa1);
    CHECK(byte_at(output, output.size() - 1) == 0xc0);
  }
}

TEST_CASE("serialization - MessagePack writer uses and rewinds a temporary stack resource",
          "[serialization][messagepack][memory]") {
  caors::tracking_resource tracking{&caors::default_resource()};
  caors::arena_resource temporary{64, &tracking};
  caors::serialization::byte_buffer output;

  {
    caors::serialization::messagepack::field_writer writer{output, &temporary};
    REQUIRE(writer.begin_array(2).ok());
    REQUIRE(writer.begin_element(0).ok());
    REQUIRE(writer.write_string("first").ok());
    REQUIRE(writer.end_element().ok());
    REQUIRE(writer.begin_element(1).ok());
    REQUIRE(writer.write_string("second").ok());
    REQUIRE(writer.end_element().ok());
    REQUIRE(writer.end_array().ok());
  }

  CHECK(temporary.active_scope_count() == 0);
  REQUIRE_FALSE(output.empty());
  const caors::serialization::value_result decoded =
      caors::serialization::messagepack::parse(output);
  REQUIRE(decoded.ok());
  REQUIRE(decoded->as_sequence());
  CHECK(decoded->as_sequence()->elements.size() == 2);

  temporary.release();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("MessagePack 结果与临时帧共用栈时由调用方管理结果寿命",
          "[serialization][messagepack][memory]") {
  namespace ser = caors::serialization;
  caors::arena_resource storage{256};
  caors::arena_scope owner{storage};
  ser::byte_buffer bytes{storage};
  {
    ser::messagepack::field_writer writer{bytes, &storage};
    REQUIRE(writer.begin_array(1).ok());
    REQUIRE(writer.begin_element(0).ok());
    CHECK(writer.end_element().failed());
    CHECK(bytes.empty());
    REQUIRE(writer.write_string("result remains owned by the caller").ok());
    REQUIRE(writer.end_element().ok());
    REQUIRE(writer.end_array().ok());
  }
  auto dom = ser::messagepack::parse(bytes.view(), {}, &storage);
  REQUIRE(dom);
  CHECK(*dom->as_sequence()->elements[0].content.as_string() ==
        "result remains owned by the caller");
  CHECK(storage.active_scope_count() == 1);
}

TEST_CASE("serialization - MessagePack selects string length markers",
          "[serialization][messagepack]") {
  const auto require_marker = [](std::size_t size, std::uint8_t marker) {
    const std::string text(size, 'x');
    const caors::serialization::byte_buffer_result encoded =
        caors::serialization::messagepack::encode_plain(
            caors::value::text(std::string_view{text.data(), text.size()}).value());
    REQUIRE(encoded.ok());
    REQUIRE_FALSE(encoded->empty());
    CHECK(byte_at(encoded.value(), 0) == marker);
  };

  require_marker(31, 0xBF);
  require_marker(32, 0xD9);
  require_marker(255, 0xD9);
  require_marker(256, 0xDA);
  require_marker(65535, 0xDA);
  require_marker(65536, 0xDB);
}

TEST_CASE("serialization - MessagePack selects container length markers",
          "[serialization][messagepack]") {
  const auto require_array_marker = [](std::size_t size, std::uint8_t marker,
                                       std::span<const std::uint8_t> encoded_size) {
    caors::vector<caors::sequence_element> values;
    values.resize(size);
    const caors::serialization::byte_buffer_result encoded =
        caors::serialization::messagepack::encode_plain(
            caors::value::sequence(caors::sequence_mode::positional, values).value());
    REQUIRE(encoded.ok());
    CHECK(byte_at(encoded.value(), 0) == marker);
    for (std::size_t index = 0; index < encoded_size.size(); ++index) {
      CHECK(byte_at(encoded.value(), index + 1) == encoded_size[index]);
    }
  };

  const auto require_map_marker = [](std::size_t size, std::uint8_t marker,
                                     std::span<const std::uint8_t> encoded_size) {
    caors::vector<caors::map_entry> entries;
    entries.reserve(size);
    for (std::size_t i = 0; i < size; ++i)
      entries.push_back({caors::value{i}, {}});
    const caors::serialization::byte_buffer_result encoded =
        caors::serialization::messagepack::encode_plain(caors::value::map(entries).value());
    REQUIRE(encoded.ok());
    CHECK(byte_at(encoded.value(), 0) == marker);
    for (std::size_t index = 0; index < encoded_size.size(); ++index) {
      CHECK(byte_at(encoded.value(), index + 1) == encoded_size[index]);
    }
  };

  const std::array<std::uint8_t, 0> fixed_size{};
  const std::array<std::uint8_t, 2> size_16{{0x00, 0x10}};
  const std::array<std::uint8_t, 2> maximum_size_16{{0xFF, 0xFF}};
  const std::array<std::uint8_t, 4> minimum_size_32{{0x00, 0x01, 0x00, 0x00}};

  require_array_marker(15, 0x9F, fixed_size);
  require_array_marker(16, 0xDC, size_16);
  require_array_marker(65535, 0xDC, maximum_size_16);
  require_array_marker(65536, 0xDD, minimum_size_32);

  require_map_marker(15, 0x8F, fixed_size);
  require_map_marker(16, 0xDE, size_16);
  require_map_marker(65535, 0xDE, maximum_size_16);
  require_map_marker(65536, 0xDF, minimum_size_32);
}

TEST_CASE("serialization - MessagePack typed APIs round trip reflected objects",
          "[serialization][messagepack]") {
  auto [plans, type] = actor_plans();
  auto plan = plans.find(type).value();
  const reader_actor source{7, 95.5F, true, "Ada"};

  const auto encoded = ser::messagepack::encode(plan, source);
  REQUIRE(encoded.ok());

  reader_actor decoded{};
  REQUIRE(ser::messagepack::restore_into(plan, decoded, encoded->view()));
  CHECK(decoded.id == source.id);
  CHECK(decoded.health == source.health);
  CHECK(decoded.active == source.active);
  CHECK(decoded.name == source.name);

  const reader_actor previous = decoded;
  const std::array truncated{std::byte{0x81}, std::byte{0xA2}, std::byte{'i'}};
  REQUIRE_FALSE(ser::messagepack::restore_into(plan, decoded, truncated));
  CHECK(decoded.id == previous.id);
  CHECK(decoded.health == previous.health);
  CHECK(decoded.active == previous.active);
  CHECK(decoded.name == previous.name);
}

TEST_CASE("MessagePack 字符串由宿主持有，视图可在释放输入后建立", "[serialization][messagepack]") {
  auto registry = caors::meta::registry_builder{}.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(
      plans
          .add_root<caors::string>(ser::plan_operation::capture | ser::plan_operation::restore_into)
          .ok());
  auto frozen = plans.build().value();
  auto plan = frozen.find(registry.resolve<caors::string>()).value();
  caors::string owner;
  {
    caors::arena_resource temporary{64};
    ser::execution_options options{.scratch_resource = &temporary};
    auto bytes = ser::messagepack::encode(plan, caors::string{"Mina"}, options).value();
    REQUIRE(ser::messagepack::restore_into(plan, owner, bytes.view(), options));
  }
  std::string_view name{owner};
  CHECK(name == "Mina");
}

TEST_CASE("外层 MessagePack 写入期间可用同一暂存栈执行另一个 Plan",
          "[serialization][messagepack][memory]") {
  auto registry = caors::meta::registry_builder{}.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<int>().ok());
  auto frozen = plans.build().value();
  auto plan = frozen.find(registry.resolve<int>()).value();
  caors::tracking_resource tracking{&caors::default_resource()};
  caors::arena_resource scratch{64, &tracking};
  ser::byte_buffer bytes;
  {
    ser::messagepack::field_writer outer{bytes, &scratch};
    REQUIRE(outer.begin_array(2).ok());
    REQUIRE(outer.begin_element(0).ok());
    REQUIRE(outer.write_i64(11).ok());
    REQUIRE(outer.end_element().ok());
    const auto scopes = scratch.active_scope_count();
    REQUIRE(scopes > 0);
    auto inner = ser::messagepack::encode(plan, 22, {.scratch_resource = &scratch}).value();
    REQUIRE(ser::messagepack::parse(inner.view()).value() == caors::value{std::uint64_t{22}});
    CHECK(scratch.active_scope_count() == scopes);
    REQUIRE(outer.begin_element(1).ok());
    REQUIRE(outer.write_i64(33).ok());
    REQUIRE(outer.end_element().ok());
    REQUIRE(outer.end_array().ok());
  }
  CHECK(scratch.active_scope_count() == 0);
  CHECK(ser::messagepack::parse(bytes).value() == ser::json::parse("[11,33]").value());
  scratch.release();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("MessagePack 离线编辑已知字段时保留未知子树", "[serialization][messagepack]") {
  namespace ser = caors::serialization;
  const auto original = ser::json::parse(R"({"id":7,"extra":{"name":"persistent"}})").value();
  const auto input = ser::messagepack::encode_plain(original).value();
  caors::tracking_resource tracking{&caors::default_resource()};
  caors::arena_resource scratch{64, &tracking};
  auto document = ser::messagepack::parse(input, {}, &scratch).value();
  scratch.release();
  CHECK(tracking.statistics().bytes_in_use == 0);
  const caors::value_path id{caors::property_step{"id"}};
  auto edited = caors::replace_path(document, id, caors::value{std::uint64_t{9}}).value();
  auto saved = ser::messagepack::encode_plain(edited).value();
  auto loaded = ser::messagepack::parse(saved).value();
  const caors::value_path extra{caors::property_step{"extra"}};
  CHECK(caors::read_path(loaded, extra).value() == caors::read_path(original, extra).value());
  CHECK(caors::read_path(loaded, id).value() == caors::value{std::uint64_t{9}});
}

TEST_CASE("MessagePack 计划恢复显式 tuple Codec、稳定分支和位置序列",
          "[serialization][messagepack]") {
  using choice = decltype(variant_actor::entry);
  using scores = decltype(vector_actor::scores);
  caors::meta::registry_builder types;
  REQUIRE(types.type<entry>(caors::stable_type_id::literal("a51007eb-553f-429e-82aa-d4db28f6b035"))
              .capability(ser::cap::codec::of<entry, entry_codec>())
              .commit()
              .ok());
  constexpr auto domain = caors::guid::literal("468763a6-ce21-4a1a-9020-a91bf41aecec");
  REQUIRE(types.type<choice>(caors::stable_type_id{domain})
              .metadata(ser::variant_schema{domain, {17, 3, 41}})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  constexpr auto operations = ser::plan_operation::capture | ser::plan_operation::restore_into;
  REQUIRE(plans.add_root<entry>(operations).ok());
  REQUIRE(plans.add_root<choice>(operations).ok());
  REQUIRE(plans.add_root<scores>(operations).ok());
  auto frozen = plans.build().value();
  auto roundtrip = [&]<typename T>(const T& input) {
    auto plan = frozen.find(registry.resolve<T>()).value();
    auto bytes = ser::messagepack::encode(plan, input).value();
    T output{};
    REQUIRE(ser::messagepack::restore_into(plan, output, bytes.view()));
    CHECK(output == input);
  };
  roundtrip(entry{9, caors::string{"nine"}, 2.5F});
  roundtrip(choice{caors::string{"selected"}});
  roundtrip(scores{1, 2, 3});
}

TEST_CASE("冻结计划在修改 MessagePack 目标前报告字段类型错误",
          "[serialization][messagepack][transaction]") {
  auto [plans, type] = actor_plans();
  auto plan = plans.find(type).value();

  caors::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::value(std::int64_t{99})));
  REQUIRE(root_builder.insert("health", caors::value::text("invalid").value()));
  REQUIRE(root_builder.insert("active", caors::value(false)));
  REQUIRE(root_builder.insert("name", caors::value::text("changed").value()));
  auto root = std::move(root_builder).build().value();
  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::messagepack::encode_plain(root);
  REQUIRE(encoded.ok());

  reader_actor target{7, 95.5F, true, "original"};
  const auto status = ser::messagepack::restore_into(plan, target, encoded->view());
  REQUIRE_FALSE(status);
  CHECK(status.error().path == caors::vector<caors::string>{"health"});
  CHECK(target.id == 7);
  CHECK(target.health == 95.5F);
  CHECK(target.active);
  CHECK(target.name == "original");
}
