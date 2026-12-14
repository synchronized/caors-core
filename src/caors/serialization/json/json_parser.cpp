// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/serialization/detail/scratch_memory.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "json_number.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace caors::serialization::detail {
namespace {

class json_parser final : private json_cursor {
public:
  json_parser(std::string_view text, json::options options,
              memory::memory_resource* scratch_resource) noexcept
      : json_cursor(text, 0, text.size()), options_(options), scratch_resource_(scratch_resource) {}

  [[nodiscard]] value_result parse() {
    skip_space();
    value_result value = parse_value(0);
    if (value.failed()) {
      return value;
    }

    skip_space();
    if (!eof()) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }

    return value;
  }

private:
  [[nodiscard]] value_result parse_number() {
    const auto begin = position();
    if (auto status = skip_number(); status.failed())
      return unexpected{status};
    const std::string_view number = text_.substr(begin, position_ - begin);
    auto parsed = decode_json_number(number);
    if (!parsed)
      return unexpected{parsed.error()};
    return std::visit([](auto n) { return caors::value{n}; }, *parsed);
  }

  [[nodiscard]] bool at_container_depth_limit(std::uint32_t depth) const noexcept {
    return options_.max_parse_depth != 0 && depth >= options_.max_parse_depth;
  }

  [[nodiscard]] value_result parse_value(std::uint32_t depth) {
    skip_space();
    switch (peek()) {
    case '{':
      if (at_container_depth_limit(depth)) {
        return caors::unexpected{caors::error{errc::recursion_limit}};
      }
      return parse_object(depth + 1U);
    case '[':
      if (at_container_depth_limit(depth)) {
        return caors::unexpected{caors::error{errc::recursion_limit}};
      }
      return parse_array(depth + 1U);
    case '"': {
      containers::string value;
      const error status = parse_string(value);
      if (status.failed()) {
        return caors::unexpected{status};
      }
      return caors::value::text(value);
    }
    case 't':
      if (consume_text("true")) {
        return caors::value{true};
      }
      break;
    case 'f':
      if (consume_text("false")) {
        return caors::value{false};
      }
      break;
    case 'n':
      if (consume_text("null")) {
        return caors::value{};
      }
      break;
    default:
      if (peek() == '-' || (peek() >= '0' && peek() <= '9')) {
        return parse_number();
      }
      break;
    }

    return caors::unexpected{caors::error{errc::invalid_argument}};
  }

  [[nodiscard]] value_result parse_object(std::uint32_t depth) {
    if (!consume('{')) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }

    caors::containers::vector<caors::record_field> members{
        caors::memory::allocator<caors::record_field>{scratch_resource_}};
    skip_space();
    if (consume('}')) {
      return caors::value::record({}, members);
    }

    while (true) {
      containers::string name_text;
      error status = parse_string(name_text);
      if (status.failed()) {
        return caors::unexpected{status};
      }

      skip_space();
      if (!consume(':')) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }

      value_result value = parse_value(depth);
      if (value.failed()) {
        return value;
      }

      status = add_object_member(members, std::move(name_text), *std::move(value));
      if (status.failed()) {
        return caors::unexpected{status};
      }

      skip_space();
      if (consume('}')) {
        break;
      }

      if (!consume(',')) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }

      skip_space();
      if (consume('}')) {
        if (!options_.allow_trailing_commas) {
          return caors::unexpected{caors::error{errc::invalid_argument}};
        }
        break;
      }
    }

    return caors::value::record({}, members);
  }

  [[nodiscard]] value_result parse_array(std::uint32_t depth) {
    if (!consume('[')) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }

    caors::containers::vector<caors::sequence_element> values{
        caors::memory::allocator<caors::sequence_element>{scratch_resource_}};
    skip_space();
    if (consume(']')) {
      return caors::value::sequence(caors::sequence_mode::positional, values);
    }

    while (true) {
      value_result value = parse_value(depth);
      if (value.failed()) {
        return value;
      }

      values.push_back({{}, *std::move(value)});
      skip_space();
      if (consume(']')) {
        break;
      }

      if (!consume(',')) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }

      skip_space();
      if (consume(']')) {
        if (!options_.allow_trailing_commas) {
          return caors::unexpected{caors::error{errc::invalid_argument}};
        }
        break;
      }
    }

    return caors::value::sequence(caors::sequence_mode::positional, values);
  }

  [[nodiscard]] error add_object_member(caors::containers::vector<caors::record_field>& members,
                                        containers::string name, caors::value value) const {
    for (caors::record_field& member : members) {
      if (member.name != name) {
        continue;
      }

      switch (options_.duplicate_key_policy) {
      case json::duplicate_key_policy::use_first:
        return {};
      case json::duplicate_key_policy::use_last:
        member.content = std::move(value);
        return {};
      case json::duplicate_key_policy::reject:
        return {errc::duplicate_name};
      }
      break;
    }

    members.push_back(caors::record_field{std::move(name), std::move(value)});
    return {};
  }

  json::options options_{};
  memory::memory_resource* scratch_resource_ = nullptr;
};

} // namespace
} // namespace caors::serialization::detail

namespace caors::serialization {
value_result json::parse(std::string_view text) { return json::parse(text, json::options{}); }

value_result json::parse(std::string_view text, json::options options) {
  return json::parse(text, options, nullptr);
}

value_result json::parse(std::string_view text, json::options options,
                         caors::memory::memory_resource* scratch_resource) {
  detail::scratch_memory_scope scope{scratch_resource};
  detail::json_parser parser{text, options, scope.resource()};
  return parser.parse();
}

} // namespace caors::serialization
