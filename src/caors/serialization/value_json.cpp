// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/value_json.h"
#include "caors/serialization/error.h"
#include "detail/json_string.h"
#include "detail/utf8.h"

#include <array>
#include <charconv>
#include <cmath>

namespace caors::serialization {
namespace {

class value_json_encoder {
public:
  explicit value_json_encoder(value_json_limits limits) : limits_(limits) {}

  result<base::string> encode(const core::value& root) {
    if (limits_.max_depth > 256)
      return unexpected{error{errc::invalid_argument}};
    if (!append(R"({"$format":"caors.value","$version":1,"$value":)") || !node(root, 1) ||
        !append("}"))
      return unexpected{failure_};
    return std::move(output_);
  }

private:
  bool fail(error reason) {
    failure_ = reason;
    return false;
  }

  bool append(std::string_view text) {
    if (text.size() > limits_.max_bytes - output_.size())
      return fail(std::make_error_code(std::errc::value_too_large));
    output_.append(text);
    return true;
  }

  bool quoted(std::string_view text) {
    if (text.size() > limits_.max_string_bytes)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (text.size() > limits_.max_bytes - output_.size())
      return fail(std::make_error_code(std::errc::value_too_large));
    if (!detail::is_valid_utf8(text))
      return fail(std::make_error_code(std::errc::illegal_byte_sequence));
    return detail::append_json_string(text, [this](std::string_view part) { return append(part); });
  }

  bool uuid(base::guid id) {
    std::array<char, base::guid::text_size> buffer;
    return append("\"") && append(id.format_to(buffer)) && append("\"");
  }

  template <typename T> bool number(T v) {
    std::array<char, 64> buffer;
    const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), v);
    if (ec != std::errc{})
      return fail(std::make_error_code(ec));
    return append({buffer.data(), static_cast<std::size_t>(end - buffer.data())});
  }

  template <typename T> bool floating(T v) {
    if (std::isnan(v))
      return append("\"nan\"");
    if (std::isinf(v))
      return append(v < 0 ? "\"-inf\"" : "\"+inf\"");
    return number(v);
  }

  bool binary(std::span<const std::byte> bytes) {
    if (bytes.size() > limits_.max_binary_bytes)
      return fail(std::make_error_code(std::errc::value_too_large));
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!append("\""))
      return false;
    while (!bytes.empty()) {
      const auto count = std::min<std::size_t>(3, bytes.size());
      const unsigned a = std::to_integer<unsigned>(bytes[0]);
      const unsigned b = count > 1 ? std::to_integer<unsigned>(bytes[1]) : 0U;
      const unsigned c = count > 2 ? std::to_integer<unsigned>(bytes[2]) : 0U;
      const char group[]{alphabet[a >> 2], alphabet[((a & 3U) << 4) | (b >> 4)],
                         count > 1 ? alphabet[((b & 15U) << 2) | (c >> 6)] : '=',
                         count > 2 ? alphabet[c & 63U] : '='};
      if (!append({group, sizeof(group)}))
        return false;
      bytes = bytes.subspan(count);
    }
    return append("\"");
  }

  bool record(const core::value_record& v, std::size_t depth) {
    if (v.fields.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (v.type && !(append(R"(,"$type":)") && uuid(v.type)))
      return false;
    if (!append(R"(,"$value":{)"))
      return false;
    for (const auto& field : v.fields) {
      if ((&field != &v.fields.front() && !append(",")) || !quoted(field.name) || !append(":") ||
          !node(field.content, depth + 1))
        return false;
    }
    return append("}");
  }

  bool sequence(const core::value_sequence& v, std::size_t depth) {
    if (v.elements.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    const bool identified = v.mode == core::sequence_mode::identified;
    if (!append(identified ? R"(,"$mode":"identified","$value":[)"
                           : R"(,"$mode":"positional","$value":[)"))
      return false;
    for (const auto& element : v.elements) {
      if (&element != &v.elements.front() && !append(","))
        return false;
      if (identified &&
          !(append(R"({"$id":)") && uuid(element.identity) && append(R"(,"$value":)")))
        return false;
      if (!node(element.content, depth + 1) || (identified && !append("}")))
        return false;
    }
    return append("]");
  }

  bool map(const core::value_map& v, std::size_t depth) {
    if (v.entries.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (!append(R"(,"$value":[)"))
      return false;
    for (const auto& entry : v.entries) {
      if ((&entry != &v.entries.front() && !append(",")) || !append("[") ||
          !node(entry.key, depth + 1) || !append(",") || !node(entry.content, depth + 1) ||
          !append("]"))
        return false;
    }
    return append("]");
  }

  bool tagged(const core::tagged_value& v, std::size_t depth) {
    if (const auto* global = std::get_if<core::global_tag>(&v.tag)) {
      if (!append(R"(,"$type":)") || !uuid(global->id))
        return false;
    } else {
      const auto& scoped = std::get<core::scoped_tag>(v.tag);
      if (!append(R"(,"$domain":)") || !uuid(scoped.domain) || !append(R"(,"$case":)") ||
          !number(scoped.id))
        return false;
    }
    return append(R"(,"$value":)") && node(v.content, depth + 1);
  }

  bool node(const core::value& v, std::size_t depth) {
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit);
    if (nodes_ == limits_.max_nodes)
      return fail(std::make_error_code(std::errc::value_too_large));
    ++nodes_;
    return append(R"({"$kind":)") && payload(v, depth) && append("}");
  }

  bool payload(const core::value& v, std::size_t depth) {
    using enum core::value_kind;
    switch (v.kind()) {
    case null:
      return append(R"("null")");
    case boolean:
      return append(R"("bool","$value":)") && append(*v.get_if<bool>() ? "true" : "false");
    case int64:
      return append(R"("i64","$value":")") && number(*v.get_if<std::int64_t>()) && append("\"");
    case uint64:
      return append(R"("u64","$value":")") && number(*v.get_if<std::uint64_t>()) && append("\"");
    case float32:
      return append(R"("f32","$value":)") && floating(*v.get_if<float>());
    case float64:
      return append(R"("f64","$value":)") && floating(*v.get_if<double>());
    case guid:
      return append(R"("guid","$value":)") && uuid(*v.get_if<base::guid>());
    case string:
      return append(R"("string","$value":)") && quoted(*v.as_string());
    case binary:
      return append(R"("binary","$value":)") &&
             this->binary(v.get_if<core::shared_byte_buffer>()->view());
    case record:
      return append(R"("record")") && this->record(*v.as_record(), depth);
    case sequence:
      return append(R"("sequence")") && this->sequence(*v.as_sequence(), depth);
    case map:
      return append(R"("map")") && this->map(*v.as_map(), depth);
    case tagged:
      return append(R"("tagged")") && this->tagged(*v.as_tagged(), depth);
    }
    return fail(errc::invalid_type);
  }

  value_json_limits limits_;
  base::string output_;
  std::size_t nodes_ = 0;
  error failure_;
};

} // namespace

result<base::string> encode_value_json(const core::value& root, value_json_limits limits) {
  return value_json_encoder{limits}.encode(root);
}

} // namespace caors::serialization
