// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_JSON_CURSOR_H_
#define CAORS_SERIALIZATION_DETAIL_JSON_CURSOR_H_

#include "caors/core/containers.h"
#include "caors/serialization/error.h"
#include "../detail/utf8.h"

namespace caors::serialization::detail {

[[nodiscard]] inline error invalid_json() { return {errc::invalid_argument}; }

class json_cursor {
public:
  json_cursor(std::string_view text, std::size_t begin, std::size_t end) noexcept
      : text_(text), position_(begin), end_(end) {}

  [[nodiscard]] bool eof() const noexcept { return position_ >= end_; }
  [[nodiscard]] std::size_t position() const noexcept { return position_; }
  [[nodiscard]] char peek() const noexcept { return eof() ? '\0' : text_[position_]; }

  void skip_space() noexcept {
    while (!eof()) {
      switch (peek()) {
      case ' ':
      case '\n':
      case '\r':
      case '\t':
        ++position_;
        break;
      default:
        return;
      }
    }
  }

  [[nodiscard]] bool consume(char expected) noexcept {
    if (peek() != expected) {
      return false;
    }

    ++position_;
    return true;
  }

  [[nodiscard]] bool consume_text(std::string_view expected) noexcept {
    if (end_ - position_ < expected.size() ||
        text_.substr(position_, expected.size()) != expected) {
      return false;
    }

    position_ += expected.size();
    return true;
  }

  [[nodiscard]] error parse_string(core::string& output) {
    if (!consume('"')) {
      return invalid_json();
    }

    output.clear();
    while (!eof()) {
      const char character = text_[position_++];
      if (character == '"') {
        return is_valid_utf8(output) ? error{} : invalid_json();
      }

      if (character != '\\') {
        if (static_cast<unsigned char>(character) < 0x20U) {
          return invalid_json();
        }
        output.push_back(character);
        continue;
      }

      if (eof()) {
        return invalid_json();
      }

      const char escaped = text_[position_++];
      switch (escaped) {
      case '"':
      case '\\':
      case '/':
        output.push_back(escaped);
        break;
      case 'b':
        output.push_back('\b');
        break;
      case 'f':
        output.push_back('\f');
        break;
      case 'n':
        output.push_back('\n');
        break;
      case 'r':
        output.push_back('\r');
        break;
      case 't':
        output.push_back('\t');
        break;
      case 'u': {
        const error status = parse_unicode_escape(output);
        if (status) {
          return status;
        }
        break;
      }
      default:
        return invalid_json();
      }
    }

    return invalid_json();
  }

  [[nodiscard]] error skip_number() {
    if (consume('-')) {
      if (peek() < '0' || peek() > '9') {
        return invalid_json();
      }
    }

    if (consume('0')) {
      if (peek() >= '0' && peek() <= '9') {
        return invalid_json();
      }
    } else {
      if (peek() < '1' || peek() > '9') {
        return invalid_json();
      }
      while (peek() >= '0' && peek() <= '9') {
        ++position_;
      }
    }

    if (consume('.')) {
      if (peek() < '0' || peek() > '9') {
        return invalid_json();
      }
      while (peek() >= '0' && peek() <= '9') {
        ++position_;
      }
    }

    if (peek() == 'e' || peek() == 'E') {
      ++position_;
      if (peek() == '+' || peek() == '-') {
        ++position_;
      }
      if (peek() < '0' || peek() > '9') {
        return invalid_json();
      }
      while (peek() >= '0' && peek() <= '9') {
        ++position_;
      }
    }

    return {};
  }

private:
  [[nodiscard]] static bool is_high_surrogate(std::uint32_t value) noexcept {
    return value >= 0xD800U && value <= 0xDBFFU;
  }

  [[nodiscard]] static bool is_low_surrogate(std::uint32_t value) noexcept {
    return value >= 0xDC00U && value <= 0xDFFFU;
  }

  [[nodiscard]] static bool append_utf8(core::string& output, std::uint32_t code_point) {
    if (code_point <= 0x7FU) {
      output.push_back(static_cast<char>(code_point));
      return true;
    }

    if (code_point <= 0x7FFU) {
      output.push_back(static_cast<char>(0xC0U | (code_point >> 6U)));
      output.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
      return true;
    }

    if (code_point <= 0xFFFFU) {
      output.push_back(static_cast<char>(0xE0U | (code_point >> 12U)));
      output.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
      output.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
      return true;
    }

    if (code_point <= 0x10FFFFU) {
      output.push_back(static_cast<char>(0xF0U | (code_point >> 18U)));
      output.push_back(static_cast<char>(0x80U | ((code_point >> 12U) & 0x3FU)));
      output.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
      output.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
      return true;
    }

    return false;
  }

  [[nodiscard]] bool parse_hex4(std::uint32_t& value) noexcept {
    if (position_ + 4U > end_) {
      return false;
    }

    value = 0;
    for (std::size_t index = 0; index < 4U; ++index) {
      const char digit = text_[position_++];
      value <<= 4U;
      if (digit >= '0' && digit <= '9') {
        value += static_cast<std::uint32_t>(digit - '0');
      } else if (digit >= 'a' && digit <= 'f') {
        value += static_cast<std::uint32_t>(digit - 'a' + 10);
      } else if (digit >= 'A' && digit <= 'F') {
        value += static_cast<std::uint32_t>(digit - 'A' + 10);
      } else {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] error parse_unicode_escape(core::string& output) {
    std::uint32_t value = 0;
    if (!parse_hex4(value)) {
      return invalid_json();
    }

    if (is_high_surrogate(value)) {
      if (position_ + 6U > end_ || text_[position_] != '\\' || text_[position_ + 1U] != 'u') {
        return invalid_json();
      }

      position_ += 2U;
      std::uint32_t low = 0;
      if (!parse_hex4(low) || !is_low_surrogate(low)) {
        return invalid_json();
      }

      value = 0x10000U + (((value - 0xD800U) << 10U) | (low - 0xDC00U));
    } else if (is_low_surrogate(value)) {
      return invalid_json();
    }

    return append_utf8(output, value) ? error{} : invalid_json();
  }

protected:
  std::string_view text_{};
  std::size_t position_ = 0;
  std::size_t end_ = 0;
};

} // namespace caors::serialization::detail

#endif
