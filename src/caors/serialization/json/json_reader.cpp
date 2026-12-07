// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/field_reader.h"

#include "json_number.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace caors::serialization::json {
namespace {

using detail::invalid_json;

[[nodiscard]] bool member_name_matches_field(std::string_view name,
                                             const field_schema& field) noexcept {
  const string_name current = field.field_name;
  return !current.empty() && name == current;
}

struct parsed_json_span {
  std::size_t begin = 0;
  std::size_t end = 0;
  bool valid = false;
};

class json_span_cursor : public detail::json_cursor {
public:
  json_span_cursor(std::string_view text, options options, std::size_t begin, std::size_t end,
                   caors::memory::memory_resource* scratch, bool validate_all = false) noexcept
      : json_cursor(text, begin, end), options_(options), scratch_(scratch),
        validate_all_(validate_all) {}

  [[nodiscard]] error skip_value(std::size_t depth, parsed_json_span* span = nullptr) {
    skip_space();
    const std::size_t begin = position_;
    switch (peek()) {
    case '{':
      if (at_container_depth_limit(depth)) {
        return {errc::recursion_limit};
      }
      if (const error status = skip_object(depth + 1U); status) {
        return status;
      }
      break;
    case '[':
      if (at_container_depth_limit(depth)) {
        return {errc::recursion_limit};
      }
      if (const error status = skip_array(depth + 1U); status) {
        return status;
      }
      break;
    case '"': {
      auto ignored = containers::make_string(scratch_);
      if (const error status = parse_string(ignored); status) {
        return status;
      }
      break;
    }
    case 't':
      if (!consume_text("true")) {
        return invalid_json();
      }
      break;
    case 'f':
      if (!consume_text("false")) {
        return invalid_json();
      }
      break;
    case 'n':
      if (!consume_text("null")) {
        return invalid_json();
      }
      break;
    default:
      if (peek() == '-' || (peek() >= '0' && peek() <= '9')) {
        if (const error status = skip_number(); status) {
          return status;
        }
        if (validate_all_) {
          auto number = detail::decode_json_number(text_.substr(begin, position_ - begin));
          if (!number)
            return number.error();
        }
        break;
      }
      return invalid_json();
    }

    if (span != nullptr) {
      *span = parsed_json_span{begin, position_, true};
    }
    return {};
  }

  template <typename AddMember>
  [[nodiscard]] error scan_object_members(AddMember&& add_member, std::size_t depth,
                                          memory::memory_resource* scratch) {
    skip_space();
    if (!consume('{')) {
      return invalid_json();
    }

    skip_space();
    if (consume('}')) {
      skip_space();
      return eof() ? error{} : invalid_json();
    }

    while (true) {
      auto name = containers::make_string(scratch);
      error status = parse_string(name);
      if (status) {
        return status;
      }

      skip_space();
      if (!consume(':')) {
        return invalid_json();
      }

      parsed_json_span value{};
      status = skip_value(depth, &value);
      if (status) {
        return status;
      }

      status = add_member(std::move(name), value);
      if (status) {
        return status;
      }

      skip_space();
      if (consume('}')) {
        break;
      }

      if (!consume(',')) {
        return invalid_json();
      }

      skip_space();
      if (consume('}')) {
        if (!options_.allow_trailing_commas) {
          return invalid_json();
        }
        break;
      }
    }

    skip_space();
    return eof() ? error{} : invalid_json();
  }

  [[nodiscard]] error scan_array_elements(caors::containers::vector<parsed_json_span>& elements,
                                          std::size_t depth) {
    skip_space();
    if (!consume('[')) {
      return invalid_json();
    }

    skip_space();
    if (consume(']')) {
      skip_space();
      return eof() ? error{} : invalid_json();
    }

    while (true) {
      parsed_json_span value{};
      error status = skip_value(depth, &value);
      if (status) {
        return status;
      }
      elements.push_back(value);

      skip_space();
      if (consume(']')) {
        break;
      }

      if (!consume(',')) {
        return invalid_json();
      }

      skip_space();
      if (consume(']')) {
        if (!options_.allow_trailing_commas) {
          return invalid_json();
        }
        break;
      }
    }

    skip_space();
    return eof() ? error{} : invalid_json();
  }

  [[nodiscard]] error read_number(bool& floating, std::string_view& value) {
    skip_space();
    const auto begin = position_;
    if (auto status = skip_number())
      return status;
    value = text_.substr(begin, position_ - begin);
    floating = value.find_first_of(".eE") != std::string_view::npos;
    skip_space();
    return eof() ? error{} : invalid_json();
  }

private:
  [[nodiscard]] bool at_container_depth_limit(std::size_t depth) const noexcept {
    return options_.max_parse_depth != 0 && depth >= options_.max_parse_depth;
  }

  [[nodiscard]] error skip_object(std::size_t depth) {
    if (!consume('{')) {
      return invalid_json();
    }

    skip_space();
    if (consume('}')) {
      return {};
    }

    caors::containers::vector<containers::string> names{
        caors::memory::allocator<containers::string>{scratch_}};
    while (true) {
      auto name = containers::make_string(scratch_);
      error status = parse_string(name);
      if (status) {
        return status;
      }

      skip_space();
      if (!consume(':')) {
        return invalid_json();
      }

      status = skip_value(depth);
      if (status) {
        return status;
      }

      if (validate_all_ && options_.duplicate_key_policy == duplicate_key_policy::reject) {
        if (std::find(names.begin(), names.end(), name) != names.end())
          return errc::duplicate_name;
        names.push_back(std::move(name));
      }

      skip_space();
      if (consume('}')) {
        return {};
      }

      if (!consume(',')) {
        return invalid_json();
      }

      skip_space();
      if (consume('}')) {
        return options_.allow_trailing_commas ? error{} : invalid_json();
      }
    }
  }

  [[nodiscard]] error skip_array(std::size_t depth) {
    if (!consume('[')) {
      return invalid_json();
    }

    skip_space();
    if (consume(']')) {
      return {};
    }

    while (true) {
      error status = skip_value(depth);
      if (status) {
        return status;
      }

      skip_space();
      if (consume(']')) {
        return {};
      }

      if (!consume(',')) {
        return invalid_json();
      }

      skip_space();
      if (consume(']')) {
        return options_.allow_trailing_commas ? error{} : invalid_json();
      }
    }
  }

  options options_{};
  caors::memory::memory_resource* scratch_;
  bool validate_all_;
};

} // namespace

field_reader::field_reader(std::string_view text, options options,
                           memory::memory_resource* scratch_resource)
    : text_(text), options_(options),
      scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                    : &memory::default_resource()),
      root_{0, text.size(), true},
      object_stack_(memory::allocator<object_context>{scratch_resource_}),
      array_stack_(memory::allocator<array_context>{scratch_resource_}),
      dictionary_stack_(memory::allocator<dictionary_context>{scratch_resource_}) {
  // 子节点的区间已去除空白，根标量也遵循相同约定。
  constexpr std::string_view whitespace = " \t\n\r";
  const auto first = text.find_first_not_of(whitespace);
  if (first != std::string_view::npos)
    root_ = {first, text.find_last_not_of(whitespace) + 1, true};
}

error field_reader::validate() const {
  json_span_cursor cursor{text_, options_, 0, text_.size(), scratch_resource_, true};
  if (auto status = cursor.skip_value(0))
    return status;
  cursor.skip_space();
  return cursor.eof() ? error{} : invalid_json();
}

format_features field_reader::features() const noexcept {
  return format_features::named_fields | format_features::ordered_fields |
         format_features::self_describing;
}

error field_reader::begin_object(std::size_t field_count_hint) {
  const json_span* value = current_span();
  if (value == nullptr || !value->valid) {
    return invalid_json();
  }

  object_context context{scratch_resource_};
  context.members.reserve(field_count_hint);
  const error status = scan_object(*value, context.members, current_container_depth() + 1U);
  if (status) {
    return status;
  }

  object_stack_.push_back(std::move(context));
  return {};
}

result<std::string_view> field_reader::field_name_at(std::size_t index) const {
  if (object_stack_.empty() || index >= object_stack_.back().members.size())
    return unexpected{error{errc::not_found}};
  return std::string_view{object_stack_.back().members[index].name};
}

error field_reader::begin_field(const field_schema& field) {
  if (object_stack_.empty() || object_stack_.back().current != nullptr) {
    return invalid_json();
  }

  object_context& context = object_stack_.back();
  if (context.next_member < context.members.size() &&
      member_name_matches_field(context.members[context.next_member].name, field)) {
    context.current = &context.members[context.next_member];
    ++context.next_member;
    return {};
  }

  for (std::size_t index = 0; index < context.members.size(); ++index) {
    const object_member& member = context.members[index];
    if (member_name_matches_field(member.name, field)) {
      context.current = &member;
      if (index >= context.next_member) {
        context.next_member = index + 1U;
      }
      return {};
    }
  }

  return {errc::not_found};
}

error field_reader::begin_array(std::size_t& size) {
  const json_span* value = current_span();
  if (value == nullptr || !value->valid) {
    return invalid_json();
  }

  array_context context{scratch_resource_};
  const error status = scan_array(*value, context.elements, current_container_depth() + 1U);
  if (status) {
    return status;
  }

  size = context.elements.size();
  array_stack_.push_back(std::move(context));
  return {};
}

error field_reader::begin_element(std::size_t index) {
  if (array_stack_.empty() || array_stack_.back().current != nullptr ||
      index >= array_stack_.back().elements.size()) {
    return invalid_json();
  }

  array_stack_.back().current = &array_stack_.back().elements[index];
  return {};
}

error field_reader::begin_dictionary(std::size_t& size) {
  const json_span* value = current_span();
  if (value == nullptr || !value->valid) {
    return invalid_json();
  }

  dictionary_context context{scratch_resource_};
  const error status = scan_dictionary(*value, context.entries, current_container_depth() + 1U);
  if (status) {
    return status;
  }

  size = context.entries.size();
  dictionary_stack_.push_back(std::move(context));
  return {};
}

error field_reader::begin_entry(std::size_t index) {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry != nullptr ||
      dictionary_stack_.back().current.valid || index >= dictionary_stack_.back().entries.size()) {
    return invalid_json();
  }

  dictionary_stack_.back().entry = &dictionary_stack_.back().entries[index];
  return {};
}

error field_reader::begin_key() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = dictionary_stack_.back().entry->key;
  return {};
}

error field_reader::end_key() {
  if (dictionary_stack_.empty() || !dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = {};
  return {};
}

error field_reader::begin_value() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = dictionary_stack_.back().entry->value;
  return {};
}

error field_reader::end_value() {
  if (dictionary_stack_.empty() || !dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = {};
  return {};
}

error field_reader::end_entry() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().entry = nullptr;
  return {};
}

error field_reader::end_dictionary() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry != nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.pop_back();
  return {};
}

error field_reader::read_bool(bool& value) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  if (!span->valid || span->begin > span->end || span->end > text_.size()) {
    return invalid_json();
  }
  const std::string_view text = text_.substr(span->begin, span->end - span->begin);
  if (text == "true") {
    value = true;
    return {};
  }
  if (text == "false") {
    value = false;
    return {};
  }

  return {errc::unsupported};
}

error field_reader::read_i64(std::int64_t& value) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  bool floating = false;
  std::string_view number;
  const error status = read_number_span(*span, floating, number);
  if (status) {
    return status;
  }
  if (floating) {
    return {errc::unsupported};
  }

  const auto [_, ec] = std::from_chars(number.data(), number.data() + number.size(), value);
  return ec == std::errc{} ? error{} : error{errc::unsupported};
}

error field_reader::read_u64(std::uint64_t& value) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  bool floating = false;
  std::string_view number;
  const error status = read_number_span(*span, floating, number);
  if (status) {
    return status;
  }
  if (floating || (!number.empty() && number.front() == '-')) {
    return {errc::unsupported};
  }

  const auto [_, ec] = std::from_chars(number.data(), number.data() + number.size(), value);
  return ec == std::errc{} ? error{} : error{errc::unsupported};
}

error field_reader::read_f64(double& value) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  bool floating = false;
  std::string_view number;
  const error status = read_number_span(*span, floating, number);
  if (status) {
    return status;
  }

  const char* const begin = number.data();
  const char* const end = begin + number.size();
  const auto [parsed_end, ec] = std::from_chars(begin, end, value);
  if (floating && ec == std::errc::result_out_of_range) {
    auto parsed = detail::decode_json_number(number);
    if (parsed) {
      value = std::get<double>(*parsed);
      return {};
    }
  }
  if (ec != std::errc{} || parsed_end != end || !std::isfinite(value)) {
    return {errc::unsupported};
  }

  return {};
}

error field_reader::read_string(containers::string& value) {
  const json_span* span = current_span();
  return span != nullptr && span->valid ? read_string_span(*span, value) : invalid_json();
}

bool field_reader::is_null() const noexcept {
  const json_span* span = current_span();
  return span != nullptr && span->valid && span->begin <= span->end && span->end <= text_.size() &&
         text_.substr(span->begin, span->end - span->begin) == "null";
}

error field_reader::end_element() {
  if (array_stack_.empty() || array_stack_.back().current == nullptr) {
    return invalid_json();
  }

  array_stack_.back().current = nullptr;
  return {};
}

error field_reader::end_array() {
  if (array_stack_.empty() || array_stack_.back().current != nullptr) {
    return invalid_json();
  }

  array_stack_.pop_back();
  return {};
}

error field_reader::end_field() {
  if (object_stack_.empty() || object_stack_.back().current == nullptr) {
    return invalid_json();
  }

  object_stack_.back().current = nullptr;
  return {};
}

error field_reader::end_object() {
  if (object_stack_.empty() || object_stack_.back().current != nullptr) {
    return invalid_json();
  }

  object_stack_.pop_back();
  return {};
}

const field_reader::json_span* field_reader::current_span() const noexcept {
  const json_span* current = nullptr;
  auto select_span = [&current](const json_span* span) noexcept {
    if (span == nullptr || !span->valid) {
      return;
    }

    if (current == nullptr ||
        (span->begin >= current->begin && span->end <= current->end &&
         (span->begin != current->begin || span->end != current->end)) ||
        (span->end - span->begin < current->end - current->begin)) {
      current = span;
    }
  };

  if (!dictionary_stack_.empty() && dictionary_stack_.back().current.valid) {
    select_span(&dictionary_stack_.back().current);
  }

  if (!object_stack_.empty() && object_stack_.back().current != nullptr &&
      object_stack_.size() > array_stack_.size()) {
    select_span(&object_stack_.back().current->value);
  }

  if (!array_stack_.empty() && array_stack_.back().current != nullptr) {
    select_span(array_stack_.back().current);
  }

  if (!object_stack_.empty() && object_stack_.back().current != nullptr) {
    select_span(&object_stack_.back().current->value);
  }

  select_span(&root_);
  return current;
}

error field_reader::scan_object(json_span span, caors::containers::vector<object_member>& members,
                                std::size_t depth) const {
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  return cursor.scan_object_members(
      [&](containers::string&& name, parsed_json_span value) -> error {
        for (object_member& member : members) {
          if (member.name != name) {
            continue;
          }

          switch (options_.duplicate_key_policy) {
          case duplicate_key_policy::use_first:
            return {};
          case duplicate_key_policy::use_last:
            member.value = json_span{value.begin, value.end, value.valid};
            return {};
          case duplicate_key_policy::reject:
            return {errc::duplicate_name};
          }
          break;
        }

        members.push_back(
            object_member{std::move(name), json_span{value.begin, value.end, value.valid}});
        return {};
      },
      depth, scratch_resource_);
}

error field_reader::scan_array(json_span span, caors::containers::vector<json_span>& elements,
                               std::size_t depth) const {
  caors::containers::vector<parsed_json_span> parsed_elements{
      memory::allocator<parsed_json_span>{scratch_resource_}};
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  const error status = cursor.scan_array_elements(parsed_elements, depth);
  if (status) {
    return status;
  }

  elements.reserve(parsed_elements.size());
  for (parsed_json_span element : parsed_elements) {
    elements.push_back(json_span{element.begin, element.end, element.valid});
  }
  return {};
}

error field_reader::scan_dictionary(json_span span,
                                    caors::containers::vector<dictionary_entry>& entries,
                                    std::size_t depth) const {
  caors::containers::vector<json_span> elements{memory::allocator<json_span>{scratch_resource_}};
  error status = scan_array(span, elements, depth);
  if (status) {
    return status;
  }

  entries.reserve(elements.size());
  for (json_span entry_span : elements) {
    caors::containers::vector<json_span> pair{memory::allocator<json_span>{scratch_resource_}};
    status = scan_array(entry_span, pair, depth + 1U);
    if (status) {
      return status;
    }
    if (pair.size() != 2U) {
      return invalid_json();
    }

    entries.push_back(dictionary_entry{pair[0], pair[1]});
  }

  return {};
}

error field_reader::read_string_span(json_span span, containers::string& value) const {
  containers::string decoded;
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  error status = cursor.parse_string(decoded);
  if (status) {
    return status;
  }
  cursor.skip_space();
  if (!cursor.eof()) {
    return invalid_json();
  }

  value = std::move(decoded);
  return {};
}

error field_reader::read_number_span(json_span span, bool& floating,
                                     std::string_view& value) const {
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  return cursor.read_number(floating, value);
}

std::size_t field_reader::current_container_depth() const noexcept {
  return object_stack_.size() + array_stack_.size() + dictionary_stack_.size();
}

} // namespace caors::serialization::json
