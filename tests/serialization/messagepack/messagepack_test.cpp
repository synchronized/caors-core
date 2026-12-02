// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "immutable_value_test_support.h"

#include "caors/core/value/builder.h"

#include "../polymorphic/serialization_polymorphic_value_wrapper_test_support.h"
#include "caors/memory.h"
#include "caors/serialization/error.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/operations.h"
#include "serialization_test_support.h"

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

namespace caors::tests::serialization {

struct nested_messagepack_callback_state {
  std::size_t scope_count_before = 0;
  std::size_t scope_count_after = 0;
  bool inner_succeeded = false;
};

struct nested_messagepack_inner_actor {
  int value = 0;
};

struct nested_messagepack_callback_value {
  int value = 0;
  nested_messagepack_callback_state* state = nullptr;
};

struct nested_messagepack_callback_actor {
  int prefix = 0;
  nested_messagepack_callback_value nested{};
  int suffix = 0;
};

} // namespace caors::tests::serialization

namespace caors::serialization {

template <> struct codec_traits<caors::tests::serialization::nested_messagepack_callback_value> {
  using value_type = caors::tests::serialization::nested_messagepack_callback_value;

  static constexpr bool can_write = true;
  static constexpr bool can_read = false;
  static constexpr bool can_make_value = false;

  [[nodiscard]] static caors::error write(const context& context, writer& writer,
                                          const value_type& value) {
    auto* stack = dynamic_cast<caors::stack_resource*>(context.effective_scratch_resource());
    if (value.state != nullptr && stack != nullptr) {
      value.state->scope_count_before = stack->active_scope_count();
    }

    const caors::tests::serialization::nested_messagepack_inner_actor inner_value{value.value};
    const caors::serialization::byte_buffer_result inner = to_messagepack(context, inner_value);
    if (value.state != nullptr) {
      value.state->inner_succeeded = inner.succeeded();
      if (stack != nullptr) {
        value.state->scope_count_after = stack->active_scope_count();
      }
    }
    if (inner.failed()) {
      return inner.error();
    }

    return writer.write_i64(value.value);
  }
};

} // namespace caors::serialization

namespace {

using namespace caors::tests::serialization;

[[nodiscard]] std::uint8_t byte_at(const caors::serialization::byte_buffer& bytes,
                                   std::size_t index) {
  return std::to_integer<std::uint8_t>(bytes[index]);
}

void require_messagepack_schema_actor_metadata() {
  REQUIRE(registration_result_ok(caors::registration::type_<reader_unknown_field_actor>(
                                     "caors.test.serialization.messagepack_schema_actor")
                                     .meta()
                                     .property("id", &reader_unknown_field_actor::id)
                                     .serialization()
                                     .field("id")
                                     .commit()));
}


} // namespace

TEST_CASE("serialization - MessagePack encodes scalar values with standard markers",
          "[serialization][messagepack]") {
  const caors::serialization::byte_buffer_result positive =
      caors::serialization::encode_messagepack(caors::core::value(std::uint64_t{128}));
  REQUIRE(positive.succeeded());
  REQUIRE(positive->size() == 2);
  CHECK(byte_at(positive.value(), 0) == 0xCC);
  CHECK(byte_at(positive.value(), 1) == 0x80);

  const caors::serialization::byte_buffer_result negative =
      caors::serialization::encode_messagepack(caors::core::value(std::int64_t{-33}));
  REQUIRE(negative.succeeded());
  REQUIRE(negative->size() == 2);
  CHECK(byte_at(negative.value(), 0) == 0xD0);
  CHECK(byte_at(negative.value(), 1) == 0xDF);

  const caors::serialization::byte_buffer_result floating =
      caors::serialization::encode_messagepack(caors::core::value(1.0));
  REQUIRE(floating.succeeded());
  REQUIRE(floating->size() == 9);
  CHECK(byte_at(floating.value(), 0) == 0xCB);
  CHECK(byte_at(floating.value(), 1) == 0x3F);
  CHECK(byte_at(floating.value(), 2) == 0xF0);
}

TEST_CASE("MessagePack 游标保留多字节整数的符号和两种浮点位宽", "[serialization][messagepack]") {
  auto decode = [](std::initializer_list<std::uint8_t> bytes) {
    return caors::serialization::parse_messagepack(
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
  caors::core::record_builder root_builder;
  REQUIRE(root_builder.insert("enabled", caors::core::value(true)));

  caors::core::sequence_builder values_builder{caors::core::sequence_mode::positional};
  REQUIRE(values_builder.append({{}, caors::core::value(std::int64_t{-7})}));
  REQUIRE(values_builder.append({{}, caors::core::value(std::uint64_t{500})}));
  REQUIRE(values_builder.append({{}, caors::core::value(std::string_view{"text"})}));
  auto values = std::move(values_builder).build().value();
  REQUIRE(root_builder.insert("values", std::move(values)));
  auto root = std::move(root_builder).build().value();

  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::encode_messagepack(root);
  REQUIRE(encoded.succeeded());

  const caors::serialization::value_result decoded =
      caors::serialization::parse_messagepack(encoded.value());
  REQUIRE(decoded.succeeded());
  REQUIRE(decoded->as_record());
  const caors::core::value* enabled = test_field_value(*decoded, "enabled");
  REQUIRE(enabled != nullptr);
  CHECK(enabled->get_if<bool>());
  CHECK(*enabled->get_if<bool>());
  const caors::core::value* decoded_values = test_field_value(*decoded, "values");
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
  caors::core::value stored;
  {
    caors::stack_resource scratch{256};
    auto parsed = caors::serialization::parse_messagepack(data, {}, &scratch);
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
      caors::serialization::parse_messagepack(truncated);
  CHECK(truncated_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array binary{std::byte{0xC4}, std::byte{0x00}};
  const caors::serialization::value_result binary_result =
      caors::serialization::parse_messagepack(binary);
  CHECK(binary_result.error() == caors::error{caors::serialization::errc::unsupported});

  caors::tracking_resource result_resource{&caors::get_system_memory_resource()};
  const std::array trailing{std::byte{0x91}, std::byte{0x01}, std::byte{0xC0}};
  const caors::serialization::value_result trailing_result =
      caors::serialization::parse_messagepack(trailing, {}, &result_resource);
  CHECK(trailing_result.error() == caors::error{caors::serialization::errc::invalid_argument});
  CHECK(result_resource.statistics().bytes_in_use == 0);
}

TEST_CASE("serialization - MessagePack enforces parser limits", "[serialization][messagepack]") {
  const std::array nested{std::byte{0x91}, std::byte{0x91}, std::byte{0xC0}};
  caors::serialization::messagepack_options depth_options;
  depth_options.max_parse_depth = 1;
  const caors::serialization::value_result depth_result =
      caors::serialization::parse_messagepack(nested, depth_options);
  CHECK(depth_result.error() == caors::error{caors::serialization::errc::recursion_limit});

  const std::array text{std::byte{0xA2}, std::byte{'o'}, std::byte{'k'}};
  caors::serialization::messagepack_options string_options;
  string_options.max_string_size = 1;
  const caors::serialization::value_result string_result =
      caors::serialization::parse_messagepack(text, string_options);
  CHECK(string_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array array{std::byte{0x92}, std::byte{0xC0}, std::byte{0xC0}};
  caors::serialization::messagepack_options container_options;
  container_options.max_container_size = 1;
  const caors::serialization::value_result array_result =
      caors::serialization::parse_messagepack(array, container_options);
  CHECK(array_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  const std::array map{std::byte{0x82}, std::byte{0x01}, std::byte{0xC0}, std::byte{0x02},
                       std::byte{0xC0}};
  const caors::serialization::value_result map_result =
      caors::serialization::parse_messagepack(map, container_options);
  CHECK(map_result.error() == caors::error{caors::serialization::errc::invalid_argument});

  container_options.max_container_size = 2;
  CHECK(caors::serialization::parse_messagepack(array, container_options).succeeded());
  CHECK(caors::serialization::parse_messagepack(map, container_options).succeeded());
}

TEST_CASE("普通格式的不可变记录拒绝重复名称，原生读取仍可加载旧输入",
          "[serialization][messagepack][json]") {
  require_messagepack_schema_actor_metadata();
  const std::array<std::uint8_t, 9> bytes{0x82, 0xa2, 'i', 'd', 7, 0xa2, 'i', 'd', 8};
  const auto input = std::as_bytes(std::span{bytes});
  reader_unknown_field_actor actor{};
  REQUIRE(caors::read_messagepack_from(actor, input).succeeded());
  CHECK(actor.id == 7);
  CHECK_FALSE(caors::serialization::parse_messagepack(input));

  constexpr std::string_view json = R"({"id":7,"id":8})";
  REQUIRE(caors::read_json_from(actor, json).succeeded());
  CHECK(actor.id == 7);
  const auto ambiguous = caors::serialization::parse_json(json);
  REQUIRE_FALSE(ambiguous);
  CHECK(ambiguous.error() == caors::serialization::errc::duplicate_name);

  const std::array<std::uint8_t, 4> composite_key{0x81, 0x91, 0x01, 0x02};
  CHECK_FALSE(caors::serialization::parse_messagepack(std::as_bytes(std::span{composite_key})));
}

TEST_CASE("serialization - MessagePack temporary storage remains isolated across threads",
          "[serialization][messagepack][memory][stress]") {
  constexpr std::size_t thread_count = 4;
  constexpr std::size_t iteration_count = 128;
  const std::array encoded{std::byte{0x92}, std::byte{0x01}, std::byte{0x02}};
  std::array<caors::stack_resource*, thread_count> resources{};
  std::array<std::thread, thread_count> threads;
  std::barrier ready{static_cast<std::ptrdiff_t>(thread_count)};
  std::atomic<bool> succeeded{true};

  for (std::size_t thread_index = 0; thread_index < thread_count; ++thread_index) {
    threads[thread_index] = std::thread{[&, thread_index] {
      resources[thread_index] = &caors::library_temporary_resource();
      for (std::size_t iteration = 0; iteration < iteration_count; ++iteration) {
        const caors::serialization::value_result decoded =
            caors::serialization::parse_messagepack(encoded);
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

  caors::tracking_resource result_tracking{&caors::get_system_memory_resource()};
  caors::tracking_resource temporary_tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary{64, &temporary_tracking};
  caors::serialization::messagepack_options options;
  options.max_parse_depth = depth;

  {
    const caors::serialization::value_result decoded =
        caors::serialization::parse_messagepack(encoded, options, &temporary);
    REQUIRE(decoded.succeeded());
    CHECK(temporary.active_scope_count() == 0);
    CHECK(temporary.statistics().peak_chunk_count > 1);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);

  {
    const auto truncated = encoded.view().first(encoded.size() - 1);
    const caors::serialization::value_result decoded =
        caors::serialization::parse_messagepack(truncated, options, &temporary);
    CHECK(decoded.failed());
    CHECK(temporary.active_scope_count() == 0);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);

  temporary.reset();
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

  caors::tracking_resource result_tracking{&caors::get_system_memory_resource()};
  caors::tracking_resource temporary_tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary{128, &temporary_tracking};

  {
    const caors::serialization::value_result decoded = caors::serialization::parse_messagepack(
        encoded, caors::serialization::messagepack_options{}, &temporary);
    REQUIRE(decoded.succeeded());
    REQUIRE(decoded->as_sequence());
    CHECK(decoded->as_sequence()->elements.size() == element_count);
    CHECK(temporary.active_scope_count() == 0);
  }
  CHECK(result_tracking.statistics().bytes_in_use == 0);

  temporary.reset();
  CHECK(temporary_tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("serialization - MessagePack writer accepts generic writer events",
          "[serialization][messagepack]") {
  caors::core::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::core::value(std::uint64_t{7})));

  caors::core::sequence_builder values_builder{caors::core::sequence_mode::positional};
  REQUIRE(values_builder.append({{}, caors::core::value(true)}));
  REQUIRE(values_builder.append({{}, caors::core::value(std::int64_t{-2})}));
  auto values = std::move(values_builder).build().value();
  REQUIRE(root_builder.insert("values", std::move(values)));

  caors::core::map_builder labels_builder;
  REQUIRE(labels_builder.insert(caors::core::value(std::uint64_t{3}),
                                caors::core::value(std::string_view{"three"})));
  auto labels = std::move(labels_builder).build().value();
  REQUIRE(root_builder.insert("labels", std::move(labels)));
  auto root = std::move(root_builder).build().value();

  caors::serialization::messagepack_writer writer;
  REQUIRE(caors::serialization::write_value_to(writer, root).succeeded());
  REQUIRE_FALSE(writer.bytes().empty());

  const caors::serialization::value_result decoded =
      caors::serialization::parse_messagepack(writer.bytes());
  REQUIRE(decoded.succeeded());
  const caors::core::value* id = test_field_value(*decoded, "id");
  REQUIRE(id != nullptr);
  CHECK(*id->get_if<std::uint64_t>() == 7);
  const caors::core::value* decoded_values = test_field_value(*decoded, "values");
  REQUIRE(decoded_values != nullptr);
  REQUIRE(decoded_values->as_sequence());
  CHECK(*decoded_values->as_sequence()->elements[0].content.get_if<bool>());
  CHECK(*decoded_values->as_sequence()->elements[1].content.get_if<std::int64_t>() == -2);
  const caors::core::value* decoded_labels = test_field_value(*decoded, "labels");
  REQUIRE(decoded_labels != nullptr);
  REQUIRE(decoded_labels->as_map());
  REQUIRE(decoded_labels->as_map()->entries.size() == 1);
  CHECK(*decoded_labels->as_map()->entries[0].key.get_if<std::uint64_t>() == 3);
  CHECK(*decoded_labels->as_map()->entries[0].content.as_string() == "three");

  writer.reset();
  CHECK(writer.bytes().empty());
  REQUIRE(writer.write_null().succeeded());
  REQUIRE(writer.bytes().size() == 1);
  CHECK(byte_at(writer.bytes(), 0) == 0xC0);
}

TEST_CASE("MessagePack 回填实际字段数并在根完成后发布", "[serialization][messagepack]") {
  namespace ser = caors::serialization;
  ser::byte_buffer output;
  ser::messagepack_writer writer{output};
  const ser::field_schema field{ser::make_field("f")};
  for (std::size_t count : {15U, 16U, 65535U, 65536U}) {
    writer.reset();
    REQUIRE_FALSE(writer.begin_array(1));
    REQUIRE_FALSE(writer.begin_element(0));
    REQUIRE_FALSE(writer.begin_object({}));
    bool ok = true;
    for (std::size_t i = 0; i < count && ok; ++i)
      ok = !writer.begin_field(field) && !writer.write_null() && !writer.end_field();
    REQUIRE(ok);
    REQUIRE_FALSE(writer.end_object());
    REQUIRE_FALSE(writer.end_element());
    CHECK(output.empty());
    REQUIRE_FALSE(writer.end_array());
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
  caors::tracking_resource tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary{64, &tracking};
  caors::serialization::byte_buffer output;

  {
    caors::serialization::messagepack_writer writer{output, &temporary};
    REQUIRE(writer.begin_array(2).succeeded());
    REQUIRE(writer.begin_element(0).succeeded());
    REQUIRE(writer.write_string("first").succeeded());
    REQUIRE(writer.end_element().succeeded());
    REQUIRE(writer.begin_element(1).succeeded());
    REQUIRE(writer.write_string("second").succeeded());
    REQUIRE(writer.end_element().succeeded());
    REQUIRE(writer.end_array().succeeded());
  }

  CHECK(temporary.active_scope_count() == 0);
  REQUIRE_FALSE(output.empty());
  const caors::serialization::value_result decoded =
      caors::serialization::parse_messagepack(output);
  REQUIRE(decoded.succeeded());
  REQUIRE(decoded->as_sequence());
  CHECK(decoded->as_sequence()->elements.size() == 2);

  temporary.reset();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("MessagePack 结果与临时帧共用栈时由调用方管理结果寿命",
          "[serialization][messagepack][memory]") {
  namespace ser = caors::serialization;
  caors::stack_resource storage{256};
  caors::memory::stack_scope owner{storage};
  ser::byte_buffer bytes{storage};
  {
    ser::messagepack_writer writer{bytes, &storage};
    REQUIRE_FALSE(writer.begin_array(1));
    REQUIRE_FALSE(writer.begin_element(0));
    CHECK(writer.end_element());
    CHECK(bytes.empty());
    REQUIRE_FALSE(writer.write_string("result remains owned by the caller"));
    REQUIRE_FALSE(writer.end_element());
    REQUIRE_FALSE(writer.end_array());
  }
  auto dom = ser::parse_messagepack(bytes.view(), {}, &storage);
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
        caors::serialization::encode_messagepack(
            caors::core::value(std::string_view{text.data(), text.size()}));
    REQUIRE(encoded.succeeded());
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
    caors::vector<caors::core::sequence_element> values;
    values.resize(size);
    const caors::serialization::byte_buffer_result encoded =
        caors::serialization::encode_messagepack(
            caors::core::value::sequence(caors::core::sequence_mode::positional, values).value());
    REQUIRE(encoded.succeeded());
    CHECK(byte_at(encoded.value(), 0) == marker);
    for (std::size_t index = 0; index < encoded_size.size(); ++index) {
      CHECK(byte_at(encoded.value(), index + 1) == encoded_size[index]);
    }
  };

  const auto require_map_marker = [](std::size_t size, std::uint8_t marker,
                                     std::span<const std::uint8_t> encoded_size) {
    caors::vector<caors::core::map_entry> entries;
    entries.reserve(size);
    for (std::size_t i = 0; i < size; ++i)
      entries.push_back({caors::core::value{i}, {}});
    const caors::serialization::byte_buffer_result encoded =
        caors::serialization::encode_messagepack(caors::core::value::map(entries).value());
    REQUIRE(encoded.succeeded());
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
  require_reader_actor_metadata();
  const reader_actor source{7, 95.5F, true, "Ada"};

  const caors::serialization::byte_buffer_result encoded = caors::to_messagepack(source);
  REQUIRE(encoded.succeeded());

  reader_actor decoded{};
  REQUIRE(caors::read_messagepack_from(decoded, encoded.value()).succeeded());
  CHECK(decoded.id == source.id);
  CHECK(decoded.health == source.health);
  CHECK(decoded.active == source.active);
  CHECK(decoded.name == source.name);

  const reader_actor previous = decoded;
  const std::array truncated{std::byte{0x81}, std::byte{0xA2}, std::byte{'i'}};
  const caors::error status = caors::read_messagepack_from(decoded, truncated);
  CHECK(status == caors::error{caors::serialization::errc::invalid_argument});
  CHECK(decoded.id == previous.id);
  CHECK(decoded.health == previous.health);
  CHECK(decoded.active == previous.active);
  CHECK(decoded.name == previous.name);
}

TEST_CASE("serialization - MessagePack typed APIs preserve context semantics",
          "[serialization][messagepack]") {
  require_serializable_property_type<codec_string_view_actor>(
      "caors.test.serialization.messagepack_string_view_actor", "name",
      &codec_string_view_actor::name);

  const codec_string_view_actor source{"Mina"};
  const caors::serialization::byte_buffer_result encoded = caors::to_messagepack(source);
  REQUIRE(encoded.succeeded());

  codec_string_view_actor rejected{};
  CHECK(caors::read_messagepack_from(rejected, encoded.value()) ==
        caors::serialization::errc::unsupported);

  caors::serialization::string_storage storage;
  caors::tracking_resource result_tracking{&caors::get_system_memory_resource()};
  caors::tracking_resource temporary_tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary_resource{64, &temporary_tracking};
  caors::serialization::context context;
  context.state.storage.string_view_storage = &storage;
  context.resolvers.memory.result_resource = &result_tracking;
  context.resolvers.memory.scratch_resource = &temporary_resource;
  codec_string_view_actor decoded{};
  REQUIRE(caors::read_messagepack_from(context, decoded, encoded.value()).succeeded());
  CHECK(decoded.name == "Mina");
  CHECK(result_tracking.statistics().bytes_in_use == 0);
  CHECK(temporary_resource.active_scope_count() == 0);

  temporary_resource.reset();
  CHECK(temporary_tracking.statistics().bytes_in_use == 0);
  CHECK(decoded.name == "Mina");
}

TEST_CASE("serialization - nested MessagePack codec preserves outer temporary frames",
          "[serialization][messagepack][memory]") {
  REQUIRE(registration_result_ok(caors::registration::type_<nested_messagepack_inner_actor>(
                                     "caors.test.serialization.nested_messagepack_inner_actor")
                                     .meta()
                                     .property("value", &nested_messagepack_inner_actor::value)
                                     .serialization()
                                     .field("value")
                                     .commit()));
  REQUIRE(registration_result_ok(caors::registration::type_<nested_messagepack_callback_value>(
                                     "caors.test.serialization.nested_messagepack_callback_value")
                                     .commit()));
  REQUIRE(registration_result_ok(caors::registration::type_<nested_messagepack_callback_actor>(
                                     "caors.test.serialization.nested_messagepack_callback_actor")
                                     .meta()
                                     .property("prefix", &nested_messagepack_callback_actor::prefix)
                                     .property("nested", &nested_messagepack_callback_actor::nested)
                                     .property("suffix", &nested_messagepack_callback_actor::suffix)
                                     .serialization()
                                     .field("prefix")
                                     .field("nested")
                                     .field("suffix")
                                     .commit()));

  caors::tracking_resource temporary_tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary_resource{64, &temporary_tracking};
  caors::serialization::context context;
  context.resolvers.memory.scratch_resource = &temporary_resource;

  nested_messagepack_callback_state callback_state{};
  const nested_messagepack_callback_actor source{
      11, nested_messagepack_callback_value{22, &callback_state}, 33};
  const caors::serialization::byte_buffer_result encoded = caors::to_messagepack(context, source);

  CAPTURE(callback_state.inner_succeeded, callback_state.scope_count_before,
          callback_state.scope_count_after);
  REQUIRE(encoded.succeeded());
  CHECK(callback_state.inner_succeeded);
  CHECK(callback_state.scope_count_before == 1);
  CHECK(callback_state.scope_count_after == 1);
  CHECK(temporary_resource.active_scope_count() == 0);
  CHECK(temporary_resource.statistics().mark_count == 2);
  CHECK(temporary_resource.statistics().rewind_count == 2);

  const caors::serialization::value_result decoded =
      caors::serialization::parse_messagepack(encoded.value());
  REQUIRE(decoded.succeeded());
  REQUIRE(decoded->as_record());
  REQUIRE(test_field_value(*decoded, "prefix") != nullptr);
  REQUIRE(test_field_value(*decoded, "nested") != nullptr);
  REQUIRE(test_field_value(*decoded, "suffix") != nullptr);
  CHECK(*test_field_value(*decoded, "prefix")->get_if<std::uint64_t>() == 11);
  CHECK(*test_field_value(*decoded, "nested")->get_if<std::uint64_t>() == 22);
  CHECK(*test_field_value(*decoded, "suffix")->get_if<std::uint64_t>() == 33);

  temporary_resource.reset();
  CHECK(temporary_tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("MessagePack 类型化读取在写入前验证整份输入并按首次出现的字段匹配",
          "[serialization][messagepack]") {
  require_messagepack_schema_actor_metadata();
  // 未知数组位于两个同名字段之前，其中的嵌套 map 使用整数键。
  const std::array<std::uint8_t, 20> data{
      0x83, 0xa5, 'e', 'x', 't', 'r', 'a', 0x91, 0x81, 0x01, 0x90,
      0xa2, 'i', 'd', 7, 0xa2, 'i', 'd', 8, 0xc1};
  const auto bytes = std::as_bytes(std::span{data});
  caors::tracking_resource result_resource{&caors::get_system_memory_resource()};
  caors::serialization::context context;
  context.resolvers.memory.result_resource = &result_resource;
  reader_unknown_field_actor target{};
  REQUIRE(caors::read_messagepack_from(context, target, bytes.first(bytes.size() - 1)).succeeded());
  CHECK(target.id == 7);
  CHECK(result_resource.statistics().allocation_count == 0);

  target.id = 42;
  CHECK(caors::read_messagepack_from(context, target, bytes) ==
        caors::serialization::errc::invalid_argument);
  CHECK(target.id == 42);
  caors::serialization::messagepack_options limits;
  limits.max_parse_depth = 2;
  CHECK(caors::read_messagepack_from(context, target, bytes.first(bytes.size() - 1), limits) ==
        caors::serialization::errc::recursion_limit);
  CHECK(target.id == 42);
}

TEST_CASE("serialization - MessagePack typed APIs preserve unknown field policies",
          "[serialization][messagepack][schema]") {
  require_messagepack_schema_actor_metadata();

  caors::core::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::core::value(std::int64_t{7})));
  REQUIRE(root_builder.insert("extra", caors::core::value(std::int64_t{99})));
  auto root = std::move(root_builder).build().value();
  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::encode_messagepack(root);
  REQUIRE(encoded.succeeded());

  reader_unknown_field_actor ignored{};
  REQUIRE(caors::read_messagepack_from(ignored, encoded.value()).succeeded());
  CHECK(ignored.id == 7);

  caors::serialization::context reject_context;
  reject_context.config.schema.unknown_fields = caors::serialization::unknown_field_policy::reject;
  reader_unknown_field_actor rejected{};
  CHECK(caors::read_messagepack_from(reject_context, rejected, encoded.value()) ==
        caors::error{caors::serialization::errc::invalid_field});

  caors::vector<caors::core::record_field> preserved_fields;
  caors::serialization::context preserve_context;
  preserve_context.config.schema.unknown_fields =
      caors::serialization::unknown_field_policy::preserve;
  preserve_context.state.schema.preserved_unknown_fields = &preserved_fields;
  reader_unknown_field_actor preserved{};
  REQUIRE(caors::read_messagepack_from(preserve_context, preserved, encoded.value()).succeeded());
  CHECK(preserved.id == 7);
  REQUIRE(preserved_fields.size() == 1);
  CHECK(preserved_fields.front().name == caors::string_name{"extra"});
  CHECK(*preserved_fields.front().content.get_if<std::uint64_t>() == 99);
}

TEST_CASE("serialization - preserved MessagePack fields outlive temporary storage",
          "[serialization][messagepack][schema][memory]") {
  require_messagepack_schema_actor_metadata();

  caors::core::record_builder extra_builder;
  REQUIRE(extra_builder.insert("name", caors::core::value(std::string_view{"persistent"})));
  auto extra = std::move(extra_builder).build().value();
  caors::core::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::core::value(std::int64_t{7})));
  REQUIRE(root_builder.insert("extra", std::move(extra)));
  auto root = std::move(root_builder).build().value();
  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::encode_messagepack(root);
  REQUIRE(encoded.succeeded());

  caors::tracking_resource result_tracking{&caors::get_system_memory_resource()};
  caors::tracking_resource temporary_tracking{&caors::get_system_memory_resource()};
  caors::stack_resource temporary_resource{64, &temporary_tracking};

  {
    caors::vector<caors::core::record_field> preserved_fields{
        caors::vector<caors::core::record_field>::allocator_type{&result_tracking}};
    caors::serialization::context context;
    context.config.schema.unknown_fields = caors::serialization::unknown_field_policy::preserve;
    context.state.schema.preserved_unknown_fields = &preserved_fields;
    context.resolvers.memory.result_resource = &result_tracking;
    context.resolvers.memory.scratch_resource = &temporary_resource;

    reader_unknown_field_actor decoded{};
    REQUIRE(caors::read_messagepack_from(context, decoded, encoded.value()).succeeded());
    REQUIRE(preserved_fields.size() == 1);
    CHECK(result_tracking.statistics().bytes_in_use > 0);
    CHECK(temporary_resource.active_scope_count() == 0);

    temporary_resource.reset();
    CHECK(temporary_tracking.statistics().bytes_in_use == 0);

    const caors::core::value* name = test_field_value(preserved_fields.front().content, "name");
    REQUIRE(name != nullptr);
    REQUIRE(name->as_string() != nullptr);
    CHECK(*name->as_string() == "persistent");
  }

  CHECK(result_tracking.statistics().bytes_in_use == 0);
}


TEST_CASE("serialization - MessagePack typed APIs round trip nested and standard containers",
          "[serialization][messagepack][typed]") {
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
  require_serializable_property_type<vector_actor>("caors.test.serialization.vector_actor",
                                                   "scores", &vector_actor::scores);
  require_positional_codec<decltype(tuple_actor::entry)>();
  require_serializable_property_type<tuple_actor>("caors.test.serialization.tuple_actor", "entry",
                                                  &tuple_actor::entry);
  require_serializable_property_type<variant_actor>("caors.test.serialization.variant_actor",
                                                    "entry", &variant_actor::entry);

  const nested_actor nested_source{7, nested_stats{3, 12.5F}};
  const caors::serialization::byte_buffer_result nested_bytes =
      caors::to_messagepack(nested_source);
  REQUIRE(nested_bytes.succeeded());
  nested_actor nested_decoded{};
  REQUIRE(caors::read_messagepack_from(nested_decoded, nested_bytes.value()).succeeded());
  CHECK(nested_decoded.id == 7);
  CHECK(nested_decoded.stats.level == 3);
  CHECK(nested_decoded.stats.score == 12.5F);

  const vector_actor vector_source{{1, 2, 3}};
  const caors::serialization::byte_buffer_result vector_bytes =
      caors::to_messagepack(vector_source);
  REQUIRE(vector_bytes.succeeded());
  vector_actor vector_decoded{};
  REQUIRE(caors::read_messagepack_from(vector_decoded, vector_bytes.value()).succeeded());
  CHECK(vector_decoded.scores == caors::vector<int>{1, 2, 3});

  const tuple_actor tuple_source{{9, caors::string{"nine"}, 2.5F}};
  const caors::serialization::byte_buffer_result tuple_bytes = caors::to_messagepack(tuple_source);
  REQUIRE(tuple_bytes.succeeded());
  tuple_actor tuple_decoded{};
  REQUIRE(caors::read_messagepack_from(tuple_decoded, tuple_bytes.value()).succeeded());
  CHECK(std::get<0>(tuple_decoded.entry) == 9);
  CHECK(std::get<1>(tuple_decoded.entry) == "nine");
  CHECK(std::get<2>(tuple_decoded.entry) == 2.5F);

  variant_actor variant_source{};
  variant_source.entry = caors::string{"selected"};
  const caors::serialization::byte_buffer_result variant_bytes =
      caors::to_messagepack(variant_source);
  REQUIRE(variant_bytes.succeeded());
  variant_actor variant_decoded{};
  REQUIRE(caors::read_messagepack_from(variant_decoded, variant_bytes.value()).succeeded());
  REQUIRE(std::holds_alternative<caors::string>(variant_decoded.entry));
  CHECK(std::get<caors::string>(variant_decoded.entry) == "selected");
}

TEST_CASE("serialization - MessagePack typed APIs preserve polymorphic envelopes",
          "[serialization][messagepack][polymorphic]") {
  using namespace caors::tests::serialization::polymorphic_value_wrapper;
  require_polymorphic_value_metadata();
  polymorphic_value_holder source;
  auto player = std::make_unique<polymorphic_value_player>();
  player->level = 17;
  player->name = "Mina";
  source.owner = std::move(player);
  caors::serialization::context context;
  auto encoded = caors::to_messagepack(context, source);
  REQUIRE(encoded);
  polymorphic_value_holder decoded;
  REQUIRE(caors::read_messagepack_from(context, decoded, *encoded).succeeded());
  const auto* restored = dynamic_cast<const polymorphic_value_player*>(decoded.owner.get());
  REQUIRE(restored);
  CHECK(restored->level == 17);
  CHECK(restored->name == "Mina");
  CHECK_FALSE(decoded.shared);
}

TEST_CASE("serialization - MessagePack typed read failures stop at the failing field",
          "[serialization][messagepack][transaction]") {
  require_reader_actor_metadata();

  caors::core::record_builder root_builder;
  REQUIRE(root_builder.insert("id", caors::core::value(std::int64_t{99})));
  REQUIRE(root_builder.insert("health", caors::core::value(std::string_view{"invalid"})));
  REQUIRE(root_builder.insert("active", caors::core::value(false)));
  REQUIRE(root_builder.insert("name", caors::core::value(std::string_view{"changed"})));
  auto root = std::move(root_builder).build().value();
  const caors::serialization::byte_buffer_result encoded =
      caors::serialization::encode_messagepack(root);
  REQUIRE(encoded.succeeded());

  reader_actor target{7, 95.5F, true, "original"};
  const caors::error status = caors::read_messagepack_from(target, encoded.value());
  REQUIRE(status.failed());
  CHECK(status.code().category() == caors::serialization::error_category());
  CHECK(target.id == 99);
  CHECK(target.health == 95.5F);
  CHECK(target.active);
  CHECK(target.name == "original");
}
