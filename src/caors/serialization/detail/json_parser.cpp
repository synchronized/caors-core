// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "internal.h"
#include "json_cursor.h"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

namespace caors::serialization::detail {
namespace {

class json_parser final : private json_cursor {
public:
  json_parser(std::string_view text, json_options options,
              memory::memory_resource* result_resource) noexcept
      : json_cursor(text, 0, text.size()), options_(options), result_resource_(result_resource) {}

  [[nodiscard]] variant_result parse() {
    skip_space();
    variant_result value = parse_value(0);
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
  [[nodiscard]] variant_result parse_number() {
    const auto begin = position();
    if (auto status = skip_number())
      return unexpected{status};
    const std::string_view number = text_.substr(begin, position_ - begin);
    if (number.find_first_of(".eE") != std::string_view::npos) {
      double value = 0.0;
      const std::string text{number};
      char* end = nullptr;
      value = std::strtod(text.c_str(), &end);
      if (end != text.c_str() + text.size() || !std::isfinite(value)) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }
      return variant::from(value, result_resource_);
    }

    if (!number.empty() && number.front() == '-') {
      std::int64_t value = 0;
      const auto [_, ec] = std::from_chars(number.data(), number.data() + number.size(), value);
      if (ec != std::errc{}) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }
      return variant::from(value, result_resource_);
    }

    std::uint64_t value = 0;
    const auto [_, ec] = std::from_chars(number.data(), number.data() + number.size(), value);
    if (ec != std::errc{}) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }
    return variant::from(value, result_resource_);
  }

  [[nodiscard]] bool at_container_depth_limit(std::uint32_t depth) const noexcept {
    return options_.max_parse_depth != 0 && depth >= options_.max_parse_depth;
  }

  [[nodiscard]] variant_result parse_value(std::uint32_t depth) {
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
      core::string value;
      const error status = parse_string(value);
      if (status) {
        return caors::unexpected{status};
      }
      return variant::from(value, result_resource_);
    }
    case 't':
      if (consume_text("true")) {
        return variant::from(true, result_resource_);
      }
      break;
    case 'f':
      if (consume_text("false")) {
        return variant::from(false, result_resource_);
      }
      break;
    case 'n':
      if (consume_text("null")) {
        return variant::null(result_resource_);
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

  [[nodiscard]] variant_result parse_object(std::uint32_t depth) {
    if (!consume('{')) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }

    variant::object_type members{variant::object_type::allocator_type{result_resource_}};
    skip_space();
    if (consume('}')) {
      return variant::object(std::move(members));
    }

    while (true) {
      core::string name_text;
      error status = parse_string(name_text);
      if (status) {
        return caors::unexpected{status};
      }
      base::string_name name{name_text};

      skip_space();
      if (!consume(':')) {
        return caors::unexpected{caors::error{errc::invalid_argument}};
      }

      variant_result value = parse_value(depth);
      if (value.failed()) {
        return value;
      }

      status = add_object_member(members, name, *std::move(value));
      if (status) {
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

    return variant::object(std::move(members));
  }

  [[nodiscard]] variant_result parse_array(std::uint32_t depth) {
    if (!consume('[')) {
      return caors::unexpected{caors::error{errc::invalid_argument}};
    }

    variant::array_type values{variant::array_type::allocator_type{result_resource_}};
    skip_space();
    if (consume(']')) {
      return variant::array(std::move(values));
    }

    while (true) {
      variant_result value = parse_value(depth);
      if (value.failed()) {
        return value;
      }

      values.push_back(*std::move(value));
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

    return variant::array(std::move(values));
  }

  [[nodiscard]] error add_object_member(variant::object_type& members, base::string_name name,
                                        variant value) const {
    for (meta::variant_member& member : members) {
      if (member.name != name) {
        continue;
      }

      switch (options_.duplicate_key_policy) {
      case json_duplicate_key_policy::keep_all:
        break;
      case json_duplicate_key_policy::use_first:
        return {};
      case json_duplicate_key_policy::use_last:
        member.value = std::move(value);
        return {};
      case json_duplicate_key_policy::reject:
        return {errc::duplicate_name};
      }
      break;
    }

    members.push_back(meta::variant_member{name, 0, std::move(value)});
    return {};
  }

  json_options options_{};
  memory::memory_resource* result_resource_ = nullptr;
};

} // namespace

variant_result parse_json_value(std::string_view text, json_options options,
                                memory::memory_resource* result_resource) {
  json_parser parser{text, options, result_resource};
  return parser.parse();
}

} // namespace caors::serialization::detail
