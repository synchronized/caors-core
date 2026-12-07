// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/messagepack/field_writer.h"
#include "caors/serialization/messagepack/writer.h"

#include "caors/identity/runtime/string_name.h"
#include "caors/memory/arena/arena_resource.h"
#include "messagepack_output.h"
#include "../plan/plan_set_data.h"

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

using detail::mp::append_big_endian;
using detail::mp::append_byte;
using detail::mp::append_signed;
using detail::mp::append_size;
using detail::mp::append_string;
using detail::mp::append_unsigned;

error append_value(byte_buffer& output, const data::value& value) {
  switch (value.kind()) {
  case data::value_kind::null:
    append_byte(output, 0xC0U);
    return {};
  case data::value_kind::boolean:
    append_byte(output, *value.get_if<bool>() ? 0xC3U : 0xC2U);
    return {};
  case data::value_kind::int64:
    append_signed(output, *value.get_if<std::int64_t>());
    return {};
  case data::value_kind::uint64:
    append_unsigned(output, *value.get_if<std::uint64_t>());
    return {};
  case data::value_kind::float32:
    append_byte(output, 0xCBU);
    append_big_endian(output,
                      std::bit_cast<std::uint64_t>(static_cast<double>(*value.get_if<float>())));
    return {};
  case data::value_kind::float64:
    append_byte(output, 0xCBU);
    append_big_endian(output, std::bit_cast<std::uint64_t>(*value.get_if<double>()));
    return {};
  case data::value_kind::string:
    return append_string(output, *value.as_string());
  case data::value_kind::sequence: {
    if (value.as_sequence()->mode != data::sequence_mode::positional)
      return errc::unsupported;
    error status = append_size(output, value.as_sequence()->elements.size(), 0x90U, 0xDCU, 0xDDU);
    if (status) {
      return status;
    }
    for (const auto& element : value.as_sequence()->elements) {
      status = append_value(output, element.content);
      if (status) {
        return status;
      }
    }
    return {};
  }
  case data::value_kind::map: {
    error status = append_size(output, value.as_map()->entries.size(), 0x80U, 0xDEU, 0xDFU);
    if (status) {
      return status;
    }
    for (const data::map_entry& entry : value.as_map()->entries) {
      status = append_value(output, entry.key);
      if (!status) {
        status = append_value(output, entry.content);
      }
      if (status) {
        return status;
      }
    }
    return {};
  }
  case data::value_kind::record: {
    if (value.as_record()->type)
      return errc::unsupported;
    error status = append_size(output, value.as_record()->fields.size(), 0x80U, 0xDEU, 0xDFU);
    if (status) {
      return status;
    }
    for (const data::record_field& member : value.as_record()->fields) {
      status = append_string(output, member.name);
      if (!status) {
        status = append_value(output, member.content);
      }
      if (status) {
        return status;
      }
    }
    return {};
  }
  default:
    return unsupported_messagepack();
  }
}

} // namespace

class messagepack::field_writer::implementation {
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

  explicit implementation(caors::memory::memory_resource* scratch_resource)
      : scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                      : &memory::thread_scratch()),
        output_(&owned_output_),
        frames_(caors::containers::vector<frame>::allocator_type{scratch_resource_}) {
    begin_scratch_scope();
  }

  implementation(byte_buffer& output, caors::memory::memory_resource* scratch_resource)
      : scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                      : &memory::thread_scratch()),
        output_(&output), pending_(output.resource()),
        frames_(caors::containers::vector<frame>::allocator_type{scratch_resource_}) {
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
    if (auto* arena = dynamic_cast<memory::arena_resource*>(scratch_resource_);
        arena && !arena->is_equal(output_->resource())) {
      scratch_scope_.emplace(*arena);
    }
  }

  caors::memory::memory_resource* scratch_resource_ = nullptr;
  std::optional<memory::arena_scope> scratch_scope_{};
  byte_buffer owned_output_{};
  byte_buffer* output_ = nullptr;
  byte_buffer pending_{};
  caors::containers::vector<frame> frames_;
  bool root_written_ = false;
};

messagepack::field_writer::field_writer() : implementation_(std::make_unique<implementation>()) {}

messagepack::field_writer::field_writer(caors::memory::memory_resource* scratch_resource)
    : implementation_(std::make_unique<implementation>(scratch_resource)) {}

messagepack::field_writer::field_writer(byte_buffer& output,
                                        caors::memory::memory_resource* scratch_resource)
    : implementation_(std::make_unique<implementation>(output, scratch_resource)) {}

messagepack::field_writer::~field_writer() = default;

format_features messagepack::field_writer::features() const noexcept {
  return format_features::named_fields | format_features::ordered_fields |
         format_features::self_describing;
}

error messagepack::field_writer::begin_object() {
  return implementation_->begin_container(implementation::frame_kind::object, 0);
}

error messagepack::field_writer::begin_field(const field_schema& field) {
  const auto name = field.field_name;
  return named_field(name.view());
}

error messagepack::field_writer::named_field(std::string_view name) {
  if (implementation_->frames_.empty()) {
    return invalid_messagepack();
  }
  implementation::frame& current = implementation_->frames_.back();
  if (current.kind != implementation::frame_kind::object || current.slot_open) {
    return invalid_messagepack();
  }
  if (name.empty() || current.count == UINT32_MAX) {
    return invalid_messagepack();
  }
  if (auto status = append_string(implementation_->pending_, name))
    return status;
  current.slot_open = true;
  current.slot_written = false;
  return {};
}

error messagepack::field_writer::begin_array(std::size_t size) {
  return implementation_->begin_container(implementation::frame_kind::array, size);
}

error messagepack::field_writer::begin_element(std::size_t index) {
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

error messagepack::field_writer::begin_dictionary(std::size_t size) {
  return implementation_->begin_container(implementation::frame_kind::dictionary, size);
}

error messagepack::field_writer::begin_entry(std::size_t index) {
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

error messagepack::field_writer::begin_key() {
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

error messagepack::field_writer::end_key() {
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

error messagepack::field_writer::begin_value() {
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

error messagepack::field_writer::end_value() {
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

error messagepack::field_writer::end_entry() {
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

error messagepack::field_writer::end_dictionary() {
  return implementation_->end_container(implementation::frame_kind::dictionary);
}

error messagepack::field_writer::write_bool(bool value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_byte(out, value ? 0xc3 : 0xc2);
    return {};
  });
}

error messagepack::field_writer::write_i64(std::int64_t value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_signed(out, value);
    return {};
  });
}

error messagepack::field_writer::write_u64(std::uint64_t value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_unsigned(out, value);
    return {};
  });
}

error messagepack::field_writer::write_f32(float value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_byte(out, 0xca);
    append_big_endian(out, std::bit_cast<std::uint32_t>(value));
    return {};
  });
}

error messagepack::field_writer::write_f64(double value) {
  return implementation_->scalar([value](byte_buffer& out) -> error {
    append_byte(out, 0xcb);
    append_big_endian(out, std::bit_cast<std::uint64_t>(value));
    return {};
  });
}

error messagepack::field_writer::write_string(std::string_view value) {
  return implementation_->scalar(
      [value](byte_buffer& out) -> error { return append_string(out, value); });
}

error messagepack::field_writer::write_null() {
  return implementation_->scalar([](byte_buffer& out) -> error {
    append_byte(out, 0xc0);
    return {};
  });
}

error messagepack::field_writer::end_element() {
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

error messagepack::field_writer::end_array() {
  return implementation_->end_container(implementation::frame_kind::array);
}

error messagepack::field_writer::end_field() {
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

error messagepack::field_writer::end_object() {
  return implementation_->end_container(implementation::frame_kind::object);
}

const byte_buffer& messagepack::field_writer::bytes() const noexcept {
  return *implementation_->output_;
}

void messagepack::field_writer::reset() { implementation_->reset(); }

result<byte_buffer, plan_error> messagepack::encode(const plan& compiled, meta::const_any_ref root,
                                                    execution_options options) {
  const detail::diagnostic_context context{compiled.root_type(), plan_phase::encode};
  auto bytes = make_byte_buffer(options.result_resource);
  const auto& format = detail::format_plan::for_root(compiled);
  if (!format.direct_io) {
    auto v = compiled.capture(root, options);
    if (!v)
      return context.fail(std::move(v).error());
    auto packed = messagepack::encode(format.schema, *v, detail::format_limits(options));
    if (!packed)
      return context.fail(plan_error{packed.error()});
    bytes.append(packed->view());
    return bytes;
  }
  messagepack::writer output{bytes, options.scratch_resource};
  auto status = compiled.write(output, root, options);
  if (!status)
    return context.fail(std::move(status).error());
  if (bytes.size() > options.max_bytes)
    return context.fail(plan_error{std::make_error_code(std::errc::value_too_large)});
  return bytes;
}

byte_buffer_result messagepack::encode_plain(const data::value& value,
                                             caors::memory::memory_resource* result_resource) {
  byte_buffer bytes = make_byte_buffer(result_resource);
  if (const error status = append_value(bytes, value); status)
    return caors::unexpected{status};
  return bytes;
}

} // namespace caors::serialization
