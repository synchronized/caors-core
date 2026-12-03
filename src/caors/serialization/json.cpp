// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"
#include "detail/internal.h"
#include "detail/json_string.h"
#include "detail/utf8.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <system_error>

namespace caors::serialization {
serialization::json_field_writer::json_field_writer() noexcept
    : text_(&owned_text_), contexts_(memory::allocator<context>{nullptr}) {}

serialization::json_field_writer::json_field_writer(json_options options) noexcept
    : json_field_writer(options, nullptr) {}

serialization::json_field_writer::json_field_writer(
    json_options options, memory::memory_resource* scratch_resource) noexcept
    : options_(options), text_(&owned_text_),
      contexts_(memory::allocator<context>{scratch_resource}) {}

serialization::json_field_writer::json_field_writer(string& output)
    : json_field_writer(output, json_options{}) {}

serialization::json_field_writer::json_field_writer(string& output, json_options options)
    : json_field_writer(output, options, nullptr) {}

serialization::json_field_writer::json_field_writer(string& output, json_options options,
                                                    memory::memory_resource* scratch_resource)
    : options_(options), text_(&output), contexts_(memory::allocator<context>{scratch_resource}) {
  reset();
}

serialization::format_features serialization::json_field_writer::features() const noexcept {
  return serialization::format_features::named_fields |
         serialization::format_features::ordered_fields |
         serialization::format_features::self_describing;
}

error serialization::json_field_writer::begin_object() {
  error status = prepare_value();
  if (status) {
    return status;
  }

  status = write_char('{');
  if (status) {
    return status;
  }

  contexts_.push_back(context{context_kind::object, true});
  mark_value_written();
  return {};
}

error serialization::json_field_writer::begin_field(const serialization::field_schema& field) {
  return named_field(detail::serialized_field_name(field).view());
}
error serialization::json_field_writer::named_field(std::string_view name) {
  if (contexts_.empty() || contexts_.back().kind != context_kind::object || expecting_value_) {
    return {errc::invalid_argument};
  }

  if (name.empty() || !detail::is_valid_utf8(name)) {
    return {errc::invalid_field};
  }

  context& current = contexts_.back();
  if (!current.first) {
    error status = write_char(',');
    if (status) {
      return status;
    }
  }

  error status = write_newline_and_indent(contexts_.size());
  if (status) {
    return status;
  }
  status = write_json_string(name);
  if (status) {
    return status;
  }
  status = write_char(':');
  if (status) {
    return status;
  }
  if (options_.pretty) {
    status = write_char(' ');
    if (status) {
      return status;
    }
  }
  current.first = false;
  expecting_value_ = true;
  return {};
}

error serialization::json_field_writer::begin_array(std::size_t) {
  error status = prepare_value();
  if (status) {
    return status;
  }

  status = write_char('[');
  if (status) {
    return status;
  }

  contexts_.push_back(context{context_kind::array, true});
  mark_value_written();
  return {};
}

error serialization::json_field_writer::begin_element(std::size_t) {
  if (contexts_.empty() || contexts_.back().kind != context_kind::array || expecting_value_) {
    return {errc::invalid_argument};
  }

  context& current = contexts_.back();
  if (!current.first) {
    error status = write_char(',');
    if (status) {
      return status;
    }
  }

  error status = write_newline_and_indent(contexts_.size());
  if (status) {
    return status;
  }
  current.first = false;
  expecting_value_ = true;
  return {};
}

error serialization::json_field_writer::begin_dictionary(std::size_t size) {
  return begin_array(size);
}

error serialization::json_field_writer::begin_entry(std::size_t index) {
  error status = begin_element(index);
  if (status) {
    return status;
  }

  return begin_array(2);
}

error serialization::json_field_writer::begin_key() { return begin_element(0); }

error serialization::json_field_writer::end_key() { return end_element(); }

error serialization::json_field_writer::begin_value() { return begin_element(1); }

error serialization::json_field_writer::end_value() { return end_element(); }

error serialization::json_field_writer::end_entry() {
  error status = end_array();
  if (status) {
    return status;
  }

  return end_element();
}

error serialization::json_field_writer::end_dictionary() { return end_array(); }

error serialization::json_field_writer::write_bool(bool value) {
  error status = prepare_value();
  if (status) {
    return status;
  }

  status = write_text(value ? "true" : "false");
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::write_i64(std::int64_t value) {
  error status = prepare_value();
  if (status) {
    return status;
  }

  std::array<char, 32> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  if (result.ec != std::errc{}) {
    return {errc::invalid_argument};
  }

  status = write_text(
      std::string_view{buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data())});
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::write_u64(std::uint64_t value) {
  error status = prepare_value();
  if (status) {
    return status;
  }

  std::array<char, 32> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  if (result.ec != std::errc{}) {
    return {errc::invalid_argument};
  }

  status = write_text(
      std::string_view{buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data())});
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::write_f32(float value) { return write_f64(value); }

error serialization::json_field_writer::write_f64(double value) {
  error status = prepare_value();
  if (status) {
    return status;
  }

  if (!std::isfinite(value)) {
    return {errc::invalid_argument};
  }

  std::array<char, 64> buffer{};
  // 使用可往返到同一浮点值的最短十进制表示。
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                    std::chars_format::general);
  if (result.ec != std::errc{})
    return {errc::invalid_argument};
  status = write_text(
      std::string_view{buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data())});
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::write_string(std::string_view value) {
  if (!detail::is_valid_utf8(value))
    return {errc::invalid_argument};
  error status = prepare_value();
  if (status) {
    return status;
  }

  status = write_json_string(value);
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::write_null() {
  error status = prepare_value();
  if (status) {
    return status;
  }

  status = write_text("null");
  if (status) {
    return status;
  }
  mark_value_written();
  return {};
}

error serialization::json_field_writer::end_element() {
  if (contexts_.empty() || contexts_.back().kind != context_kind::array || expecting_value_) {
    return {errc::invalid_argument};
  }

  return {};
}

error serialization::json_field_writer::end_array() {
  if (contexts_.empty() || contexts_.back().kind != context_kind::array || expecting_value_) {
    return {errc::invalid_argument};
  }

  const context current = contexts_.back();
  if (!current.first) {
    error status = write_newline_and_indent(contexts_.size() - 1);
    if (status) {
      return status;
    }
  }
  error status = write_char(']');
  if (status) {
    return status;
  }
  contexts_.pop_back();
  return {};
}

error serialization::json_field_writer::end_field() {
  if (contexts_.empty() || contexts_.back().kind != context_kind::object || expecting_value_) {
    return {errc::invalid_argument};
  }

  return {};
}

error serialization::json_field_writer::end_object() {
  if (contexts_.empty() || contexts_.back().kind != context_kind::object || expecting_value_) {
    return {errc::invalid_argument};
  }

  const context current = contexts_.back();
  if (!current.first) {
    error status = write_newline_and_indent(contexts_.size() - 1);
    if (status) {
      return status;
    }
  }
  error status = write_char('}');
  if (status) {
    return status;
  }
  contexts_.pop_back();
  return {};
}

void serialization::json_field_writer::reset() {
  output().clear();
  contexts_.clear();
  expecting_value_ = false;
  root_written_ = false;
}

error serialization::json_field_writer::prepare_value() {
  if (contexts_.empty()) {
    if (root_written_) {
      return {errc::invalid_argument};
    }

    return {};
  }

  if (!expecting_value_) {
    return {errc::invalid_argument};
  }

  return {};
}

void serialization::json_field_writer::mark_value_written() noexcept {
  if (contexts_.empty()) {
    root_written_ = true;
    return;
  }

  expecting_value_ = false;
}

error serialization::json_field_writer::write_char(char value) {
  output().push_back(value);
  return {};
}

error serialization::json_field_writer::write_text(std::string_view value) {
  output().append(value.data(), value.size());
  return {};
}

error serialization::json_field_writer::write_json_string(std::string_view value) {
  detail::append_json_string(value, [this](std::string_view part) {
    output().append(part);
    return true;
  });
  return {};
}

error serialization::json_field_writer::write_newline_and_indent(std::size_t depth) {
  if (!options_.pretty) {
    return {};
  }

  error status = write_char('\n');
  if (status) {
    return status;
  }

  const std::size_t spaces = depth * static_cast<std::size_t>(options_.indent);
  for (std::size_t index = 0; index < spaces; ++index) {
    status = write_char(' ');
    if (status) {
      return status;
    }
  }

  return {};
}

value_result parse_json(std::string_view text) { return parse_json(text, json_options{}); }

value_result parse_json(std::string_view text, json_options options) {
  return parse_json(text, options, nullptr);
}

value_result parse_json(std::string_view text, json_options options,
                        memory_resource* scratch_resource) {
  return detail::parse_json_value(text, options, scratch_resource);
}

} // namespace caors::serialization
