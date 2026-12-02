// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"

#include "caors/base/string_name.h"
#include "caors/memory/stack.h"
#include "detail/utf8.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::serialization {
namespace {

error invalid_messagepack() noexcept { return {errc::invalid_argument}; }

error unsupported_messagepack() noexcept { return {errc::unsupported}; }

void append_byte(byte_buffer& output, std::uint8_t value) {
  output.push_back(static_cast<std::byte>(value));
}

template <typename T> void append_big_endian(byte_buffer& output, T value) {
  static_assert(std::is_unsigned_v<T>);
  for (std::size_t shift = sizeof(T); shift != 0; --shift) {
    append_byte(output, static_cast<std::uint8_t>(value >> ((shift - 1U) * 8U)));
  }
}

void append_unsigned(byte_buffer& output, std::uint64_t value) {
  if (value <= 0x7FU) {
    append_byte(output, static_cast<std::uint8_t>(value));
  } else if (value <= std::numeric_limits<std::uint8_t>::max()) {
    append_byte(output, 0xCCU);
    append_big_endian(output, static_cast<std::uint8_t>(value));
  } else if (value <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, 0xCDU);
    append_big_endian(output, static_cast<std::uint16_t>(value));
  } else if (value <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, 0xCEU);
    append_big_endian(output, static_cast<std::uint32_t>(value));
  } else {
    append_byte(output, 0xCFU);
    append_big_endian(output, value);
  }
}

void append_signed(byte_buffer& output, std::int64_t value) {
  if (value >= 0) {
    append_unsigned(output, static_cast<std::uint64_t>(value));
  } else if (value >= -32) {
    append_byte(output, static_cast<std::uint8_t>(value));
  } else if (value >= std::numeric_limits<std::int8_t>::min()) {
    append_byte(output, 0xD0U);
    append_big_endian(output, static_cast<std::uint8_t>(value));
  } else if (value >= std::numeric_limits<std::int16_t>::min()) {
    append_byte(output, 0xD1U);
    append_big_endian(output, static_cast<std::uint16_t>(value));
  } else if (value >= std::numeric_limits<std::int32_t>::min()) {
    append_byte(output, 0xD2U);
    append_big_endian(output, static_cast<std::uint32_t>(value));
  } else {
    append_byte(output, 0xD3U);
    append_big_endian(output, static_cast<std::uint64_t>(value));
  }
}

error append_size(byte_buffer& output, std::size_t size, std::uint8_t fixed_marker,
                  std::uint8_t marker16, std::uint8_t marker32) {
  if (size <= 15U) {
    append_byte(output, static_cast<std::uint8_t>(fixed_marker | size));
  } else if (size <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, marker16);
    append_big_endian(output, static_cast<std::uint16_t>(size));
  } else if (size <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, marker32);
    append_big_endian(output, static_cast<std::uint32_t>(size));
  } else {
    return invalid_messagepack();
  }
  return {};
}

error append_string(byte_buffer& output, std::string_view value) {
  if (!detail::is_valid_utf8(value))
    return invalid_messagepack();
  if (value.size() <= 31U) {
    append_byte(output, static_cast<std::uint8_t>(0xA0U | value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint8_t>::max()) {
    append_byte(output, 0xD9U);
    append_big_endian(output, static_cast<std::uint8_t>(value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, 0xDAU);
    append_big_endian(output, static_cast<std::uint16_t>(value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, 0xDBU);
    append_big_endian(output, static_cast<std::uint32_t>(value.size()));
  } else {
    return invalid_messagepack();
  }

  const auto* begin = reinterpret_cast<const std::byte*>(value.data());
  output.append({begin, value.size()});
  return {};
}

error append_value(byte_buffer& output, const variant& value) {
  switch (value.kind()) {
  case meta::variant_kind::null:
    append_byte(output, 0xC0U);
    return {};
  case meta::variant_kind::boolean:
    append_byte(output, value.as_bool() ? 0xC3U : 0xC2U);
    return {};
  case meta::variant_kind::signed_integer:
    append_signed(output, value.as_i64());
    return {};
  case meta::variant_kind::unsigned_integer:
    append_unsigned(output, value.as_u64());
    return {};
  case meta::variant_kind::floating:
    append_byte(output, 0xCBU);
    append_big_endian(output, std::bit_cast<std::uint64_t>(value.as_f64()));
    return {};
  case meta::variant_kind::string:
    return append_string(output, value.as_string());
  case meta::variant_kind::array: {
    error status = append_size(output, value.as_array().size(), 0x90U, 0xDCU, 0xDDU);
    if (status) {
      return status;
    }
    for (const variant& element : value.as_array()) {
      status = append_value(output, element);
      if (status) {
        return status;
      }
    }
    return {};
  }
  case meta::variant_kind::dictionary: {
    error status = append_size(output, value.as_dictionary().size(), 0x80U, 0xDEU, 0xDFU);
    if (status) {
      return status;
    }
    for (const meta::variant_entry& entry : value.as_dictionary()) {
      status = append_value(output, entry.key);
      if (!status) {
        status = append_value(output, entry.value);
      }
      if (status) {
        return status;
      }
    }
    return {};
  }
  case meta::variant_kind::object: {
    error status = append_size(output, value.as_object().size(), 0x80U, 0xDEU, 0xDFU);
    if (status) {
      return status;
    }
    for (const meta::variant_member& member : value.as_object()) {
      status = append_string(output, member.name.view());
      if (!status) {
        status = append_value(output, member.value);
      }
      if (status) {
        return status;
      }
    }
    return {};
  }
  }
  return unsupported_messagepack();
}

} // namespace

class messagepack_writer::implementation {
public:
  enum class frame_kind {
    object,
    array,
    dictionary,
  };

  enum class dictionary_phase {
    idle,
    entry,
    key,
    key_done,
    key_closed,
    value,
    value_done,
    value_closed,
  };

  struct frame {
    frame_kind kind;
    std::size_t expected_size;
    std::size_t header_offset;
    std::size_t count = 0;
    bool slot_open = false;
    bool slot_written = false;
    dictionary_phase dictionary_state = dictionary_phase::idle;
  };

  implementation() : implementation(nullptr) {}

  explicit implementation(memory_resource* scratch_resource)
      : scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                      : &memory::library_temporary_resource()),
        output_(&owned_output_), frames_(vector<frame>::allocator_type{scratch_resource_}) {
    begin_scratch_scope();
  }

  implementation(byte_buffer& output, memory_resource* scratch_resource)
      : scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                      : &memory::library_temporary_resource()),
        output_(&output), pending_(output.resource()),
        frames_(vector<frame>::allocator_type{scratch_resource_}) {
    begin_scratch_scope();
    output_->clear();
  }

  [[nodiscard]] error begin_container(frame_kind kind, std::size_t expected_size) {
    if (!can_accept_value()) {
      return invalid_messagepack();
    }
    const auto offset = pending_.size();
    const auto status = kind == frame_kind::array
                            ? append_size(pending_, expected_size, 0x90, 0xdc, 0xdd)
                            : append_size(pending_, expected_size, 0x80, 0xde, 0xdf);
    if (status)
      return status;
    frames_.push_back({kind, expected_size, offset});
    return {};
  }

  [[nodiscard]] error end_container(frame_kind kind) {
    if (frames_.empty() || frames_.back().kind != kind) {
      return invalid_messagepack();
    }

    if (!frame_complete(frames_.back())) {
      return invalid_messagepack();
    }
    const auto current = frames_.back();
    if (kind == frame_kind::object) {
      // 对象允许按版本跳过字段。小 map 只需回填一个字节，较大的 map 再扩展头部。
      const auto count = current.count;
      const auto offset = current.header_offset;
      if (count <= 15) {
        pending_[offset] = static_cast<std::byte>(0x80 | count);
      } else {
        const std::size_t width = count <= UINT16_MAX ? 2 : 4;
        const auto end = pending_.size();
        pending_.resize_uninitialized(end + width);
        auto* bytes = pending_.data();
        std::memmove(bytes + offset + 1 + width, bytes + offset + 1, end - offset - 1);
        bytes[offset] = static_cast<std::byte>(width == 2 ? 0xde : 0xdf);
        for (std::size_t i = 0; i < width; ++i)
          bytes[offset + width - i] = static_cast<std::byte>((count >> (8 * i)) & 0xff);
      }
    }
    frames_.pop_back();
    finish_value();
    return {};
  }

  [[nodiscard]] bool can_accept_value() const noexcept {
    if (frames_.empty()) {
      return !root_written_;
    }

    const frame& current = frames_.back();
    switch (current.kind) {
    case frame_kind::object:
    case frame_kind::array:
      return current.slot_open && !current.slot_written;
    case frame_kind::dictionary:
      return current.dictionary_state == dictionary_phase::key ||
             current.dictionary_state == dictionary_phase::value;
    }
    return false;
  }

  template <typename Emit> error scalar(Emit emit) {
    if (!can_accept_value())
      return invalid_messagepack();
    if (auto status = emit(pending_))
      return status;
    finish_value();
    return {};
  }

  void finish_value() {
    if (frames_.empty()) {
      *output_ = std::move(pending_);
      root_written_ = true;
      return;
    }
    auto& current = frames_.back();
    if (current.kind == frame_kind::dictionary) {
      current.dictionary_state = current.dictionary_state == dictionary_phase::key
                                     ? dictionary_phase::key_done
                                     : dictionary_phase::value_done;
    } else {
      current.slot_written = true;
      ++current.count;
    }
  }

  [[nodiscard]] static bool frame_complete(const frame& value) noexcept {
    switch (value.kind) {
    case frame_kind::object:
      return !value.slot_open;
    case frame_kind::array:
      return !value.slot_open && value.count == value.expected_size;
    case frame_kind::dictionary:
      return value.dictionary_state == dictionary_phase::idle && value.count == value.expected_size;
    }
    return false;
  }

  void reset() {
    output_->clear();
    pending_.clear();
    frames_.clear();
    root_written_ = false;
  }

  void begin_scratch_scope() {
    if (auto* stack = dynamic_cast<memory::stack_resource*>(scratch_resource_);
        stack && !stack->is_equal(output_->resource())) {
      scratch_scope_.emplace(*stack);
    }
  }

  memory_resource* scratch_resource_ = nullptr;
  std::optional<memory::stack_scope> scratch_scope_{};
  byte_buffer owned_output_{};
  byte_buffer* output_ = nullptr;
  byte_buffer pending_{};
  vector<frame> frames_;
  bool root_written_ = false;
};

messagepack_writer::messagepack_writer() : implementation_(std::make_unique<implementation>()) {}

messagepack_writer::messagepack_writer(memory_resource* scratch_resource)
    : implementation_(std::make_unique<implementation>(scratch_resource)) {}

messagepack_writer::messagepack_writer(byte_buffer& output, memory_resource* scratch_resource)
    : implementation_(std::make_unique<implementation>(output, scratch_resource)) {}

messagepack_writer::~messagepack_writer() = default;

format_features messagepack_writer::features() const noexcept {
  return format_features::named_fields | format_features::ordered_fields |
         format_features::self_describing;
}

error messagepack_writer::begin_object(const type_schema&) {
  return implementation_->begin_container(implementation::frame_kind::object, 0);
}

error messagepack_writer::begin_field(const field_schema& field) {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::object || current.slot_open) {
    return invalid_messagepack();
  }
  const auto name = field.serialized_name.empty() ? field.field_name : field.serialized_name;
  if (name.empty() || current.count == UINT32_MAX) {
    return invalid_messagepack();
  }
  if (auto status = append_string(implementation_->pending_, name.view()))
    return status;
  current.slot_open = true;
  current.slot_written = false;
  return {};
}

error messagepack_writer::begin_array(std::size_t size) {
  return implementation_->begin_container(implementation::frame_kind::array, size);
}

error messagepack_writer::begin_element(std::size_t index) {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::array || current.slot_open ||
      index != current.count || index >= current.expected_size) {
    return invalid_messagepack();
  }
  current.slot_open = true;
  current.slot_written = false;
  return {};
}

error messagepack_writer::begin_dictionary(std::size_t size) {
  return implementation_->begin_container(implementation::frame_kind::dictionary, size);
}

error messagepack_writer::begin_entry(std::size_t index) {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::idle ||
      index != current.count || index >= current.expected_size) {
    return invalid_messagepack();
  }
  current.dictionary_state = implementation::dictionary_phase::entry;
  return {};
}

error messagepack_writer::begin_key() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::entry) {
    return invalid_messagepack();
  }
  current.dictionary_state = implementation::dictionary_phase::key;
  return {};
}

error messagepack_writer::end_key() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::key_done) {
    return invalid_messagepack();
  }
  current.dictionary_state = implementation::dictionary_phase::key_closed;
  return {};
}

error messagepack_writer::begin_value() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::key_closed) {
    return invalid_messagepack();
  }
  current.dictionary_state = implementation::dictionary_phase::value;
  return {};
}

error messagepack_writer::end_value() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::value_done) {
    return invalid_messagepack();
  }
  current.dictionary_state = implementation::dictionary_phase::value_closed;
  return {};
}

error messagepack_writer::end_entry() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::dictionary ||
      current.dictionary_state != implementation::dictionary_phase::value_closed) {
    return invalid_messagepack();
  }
  ++current.count;
  current.dictionary_state = implementation::dictionary_phase::idle;
  return {};
}

error messagepack_writer::end_dictionary() {
  return implementation_->end_container(implementation::frame_kind::dictionary);
}

error messagepack_writer::write_bool(bool value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_byte(out, value ? 0xc3 : 0xc2);
    return {};
  });
}

error messagepack_writer::write_i64(std::int64_t value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_signed(out, value);
    return {};
  });
}

error messagepack_writer::write_u64(std::uint64_t value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_unsigned(out, value);
    return {};
  });
}

error messagepack_writer::write_f64(double value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_byte(out, 0xcb);
    append_big_endian(out, std::bit_cast<std::uint64_t>(value));
    return {};
  });
}

error messagepack_writer::write_string(std::string_view value) {
  return implementation_->scalar(
      [value](byte_buffer& out) -> error { return append_string(out, value); });
}

error messagepack_writer::write_null() {
  return implementation_->scalar([](byte_buffer& out) -> error {
    append_byte(out, 0xc0);
    return {};
  });
}

error messagepack_writer::end_element() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::array || !current.slot_open ||
      !current.slot_written) {
    return invalid_messagepack();
  }
  current.slot_open = false;
  current.slot_written = false;
  return {};
}

error messagepack_writer::end_array() {
  return implementation_->end_container(implementation::frame_kind::array);
}

error messagepack_writer::end_field() {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::object || !current.slot_open ||
      !current.slot_written) {
    return invalid_messagepack();
  }
  current.slot_open = false;
  current.slot_written = false;
  return {};
}

error messagepack_writer::end_object() {
  return implementation_->end_container(implementation::frame_kind::object);
}

const byte_buffer& messagepack_writer::bytes() const noexcept { return *implementation_->output_; }

void messagepack_writer::reset() { implementation_->reset(); }

result<byte_buffer, plan_error> to_messagepack(const plan& compiled, meta::const_any_ref root,
                                               execution_options options) {
  auto bytes = make_byte_buffer(options.result_resource);
  messagepack_writer output{bytes, options.scratch_resource};
  auto status = compiled.write(output, root, options);
  if (!status)
    return unexpected{std::move(status).error()};
  return bytes;
}

byte_buffer_result encode_messagepack(const variant& value, memory_resource* result_resource) {
  byte_buffer bytes = make_byte_buffer(result_resource);
  if (const error status = append_value(bytes, value); status)
    return caors::unexpected{status};
  return bytes;
}

} // namespace caors::serialization
