// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json_reader.h"
#include "caors/serialization/error.h"

#include "detail/polymorphic.h"
#include "detail/json_number.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace caors::serialization {
namespace {

using detail::invalid_json;

[[nodiscard]] base::string_name serialized_field_name(const field_schema& field) noexcept {
  return field.serialized_name.empty() ? field.field_name : field.serialized_name;
}

[[nodiscard]] bool member_name_matches_field(std::string_view name,
                                             const field_schema& field) noexcept {
  const string_name current = serialized_field_name(field);
  return (!current.empty() && name == current) ||
         (!field.legacy_serialized_name.empty() && name == field.legacy_serialized_name);
}

struct parsed_json_span {
  std::size_t begin = 0;
  std::size_t end = 0;
  bool valid = false;
};

class json_span_cursor : public detail::json_cursor {
public:
  json_span_cursor(std::string_view text, json_options options, std::size_t begin, std::size_t end,
                   memory_resource* scratch, bool validate_all = false) noexcept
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
      auto ignored = core::make_string(scratch_);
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
      auto name = core::make_string(scratch);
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

  [[nodiscard]] error scan_array_elements(vector<parsed_json_span>& elements, std::size_t depth) {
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

    vector<core::string> names{allocator<core::string>{scratch_}};
    while (true) {
      auto name = core::make_string(scratch_);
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

      if (validate_all_ && options_.duplicate_key_policy == json_duplicate_key_policy::reject) {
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

  json_options options_{};
  memory_resource* scratch_;
  bool validate_all_;
};

} // namespace

json_reader::json_reader(std::string_view text, json_options options,
                         memory::memory_resource* scratch_resource)
    : text_(text), options_(options),
      scratch_resource_(scratch_resource != nullptr ? scratch_resource
                                                    : memory::get_default_memory_resource()),
      root_{0, text.size(), true},
      object_stack_(memory::allocator<object_context>{scratch_resource_}),
      array_stack_(memory::allocator<array_context>{scratch_resource_}),
      dictionary_stack_(memory::allocator<dictionary_context>{scratch_resource_}),
      polymorphic_values_(memory::allocator<json_span>{scratch_resource_}),
      polymorphic_object_depths_(memory::allocator<std::size_t>{scratch_resource_}) {
  // 子节点的区间已去除空白，根标量也遵循相同约定。
  constexpr std::string_view whitespace = " \t\n\r";
  const auto first = text.find_first_not_of(whitespace);
  if (first != std::string_view::npos)
    root_ = {first, text.find_last_not_of(whitespace) + 1, true};
}

error json_reader::validate() const {
  json_span_cursor cursor{text_, options_, 0, text_.size(), scratch_resource_, true};
  if (auto status = cursor.skip_value(0))
    return status;
  cursor.skip_space();
  return cursor.eof() ? error{} : invalid_json();
}

format_features json_reader::features() const noexcept {
  return format_features::named_fields | format_features::ordered_fields |
         format_features::self_describing;
}

error json_reader::begin_object(std::size_t field_count_hint) {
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

result<std::string_view> json_reader::field_name_at(std::size_t index) const {
  if (object_stack_.empty() || index >= object_stack_.back().members.size())
    return unexpected{error{errc::not_found}};
  return std::string_view{object_stack_.back().members[index].name};
}

error json_reader::begin_field(const field_schema& field) {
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

error json_reader::begin_array(std::size_t& size) {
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

error json_reader::begin_element(std::size_t index) {
  if (array_stack_.empty() || array_stack_.back().current != nullptr ||
      index >= array_stack_.back().elements.size()) {
    return invalid_json();
  }

  array_stack_.back().current = &array_stack_.back().elements[index];
  return {};
}

error json_reader::begin_dictionary(std::size_t& size) {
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

error json_reader::begin_entry(std::size_t index) {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry != nullptr ||
      dictionary_stack_.back().current.valid || index >= dictionary_stack_.back().entries.size()) {
    return invalid_json();
  }

  dictionary_stack_.back().entry = &dictionary_stack_.back().entries[index];
  return {};
}

error json_reader::begin_key() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = dictionary_stack_.back().entry->key;
  return {};
}

error json_reader::end_key() {
  if (dictionary_stack_.empty() || !dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = {};
  return {};
}

error json_reader::begin_value() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = dictionary_stack_.back().entry->value;
  return {};
}

error json_reader::end_value() {
  if (dictionary_stack_.empty() || !dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().current = {};
  return {};
}

error json_reader::end_entry() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry == nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.back().entry = nullptr;
  return {};
}

error json_reader::end_dictionary() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().entry != nullptr ||
      dictionary_stack_.back().current.valid) {
    return invalid_json();
  }

  dictionary_stack_.pop_back();
  return {};
}

error json_reader::read_bool(bool& value) {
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

error json_reader::read_i64(std::int64_t& value) {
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

error json_reader::read_u64(std::uint64_t& value) {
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

error json_reader::read_f64(double& value) {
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

error json_reader::read_string(string& value) {
  const json_span* span = current_span();
  return span != nullptr && span->valid ? read_string_span(*span, value) : invalid_json();
}

bool json_reader::is_null() const noexcept {
  const json_span* span = current_span();
  return span != nullptr && span->valid && span->begin <= span->end && span->end <= text_.size() &&
         text_.substr(span->begin, span->end - span->begin) == "null";
}

bool json_reader::is_polymorphic_envelope(const serialization::context& context) const noexcept {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return false;
  }

  vector<object_member> members{memory::allocator<object_member>{scratch_resource_}};
  if (scan_object(*span, members, current_container_depth() + 1U)) {
    return false;
  }

  const string_name type_field = detail::polymorphic_type_field(context);
  const string_name value_field = detail::polymorphic_value_field(context);
  bool has_type = false;
  bool has_value = false;
  for (const object_member& member : members) {
    if (member.name == type_field) {
      string ignored;
      has_type = read_string_span(member.value, ignored).succeeded();
    } else if (member.name == value_field) {
      has_value = true;
    }
  }

  return has_type && has_value;
}

error json_reader::read_polymorphic_type_guid(const serialization::context& context,
                                              type_guid& value) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  vector<object_member> members{memory::allocator<object_member>{scratch_resource_}};
  error status = scan_object(*span, members, current_container_depth() + 1U);
  if (status) {
    return status;
  }

  const string_name type_field = detail::polymorphic_type_field(context);
  for (const object_member& member : members) {
    if (member.name != type_field) {
      continue;
    }

    string text;
    status = read_string_span(member.value, text);
    if (status) {
      return status;
    }

    const std::optional<guid> parsed = guid::parse(std::string_view{text.data(), text.size()});
    if (!parsed.has_value()) {
      return {errc::invalid_type};
    }
    value = type_guid{*parsed};
    return value ? error{} : error{errc::invalid_type};
  }

  return {errc::not_found};
}

error json_reader::begin_polymorphic_value(const serialization::context& context) {
  const json_span* span = current_span();
  if (span == nullptr || !span->valid) {
    return invalid_json();
  }

  vector<object_member> members{memory::allocator<object_member>{scratch_resource_}};
  error status = scan_object(*span, members, current_container_depth() + 1U);
  if (status) {
    return status;
  }

  const string_name value_field = detail::polymorphic_value_field(context);
  for (const object_member& member : members) {
    if (member.name == value_field) {
      polymorphic_values_.push_back(member.value);
      polymorphic_object_depths_.push_back(object_stack_.size());
      return {};
    }
  }

  return {errc::not_found};
}

error json_reader::end_polymorphic_value() {
  if (polymorphic_values_.empty() || polymorphic_object_depths_.empty()) {
    return invalid_json();
  }

  polymorphic_values_.pop_back();
  polymorphic_object_depths_.pop_back();
  return {};
}

error json_reader::end_element() {
  if (array_stack_.empty() || array_stack_.back().current == nullptr) {
    return invalid_json();
  }

  array_stack_.back().current = nullptr;
  return {};
}

error json_reader::end_array() {
  if (array_stack_.empty() || array_stack_.back().current != nullptr) {
    return invalid_json();
  }

  array_stack_.pop_back();
  return {};
}

error json_reader::end_field() {
  if (object_stack_.empty() || object_stack_.back().current == nullptr) {
    return invalid_json();
  }

  object_stack_.back().current = nullptr;
  return {};
}

error json_reader::end_object() {
  if (object_stack_.empty() || object_stack_.back().current != nullptr) {
    return invalid_json();
  }

  object_stack_.pop_back();
  return {};
}

const json_reader::json_span* json_reader::current_span() const noexcept {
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

  if (!polymorphic_values_.empty()) {
    select_span(&polymorphic_values_.back());
  }

  select_span(&root_);
  return current;
}

error json_reader::scan_object(json_span span, vector<object_member>& members,
                               std::size_t depth) const {
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  return cursor.scan_object_members(
      [&](core::string&& name, parsed_json_span value) -> error {
        for (object_member& member : members) {
          if (member.name != name) {
            continue;
          }

          switch (options_.duplicate_key_policy) {
          case json_duplicate_key_policy::keep_all:
            break;
          case json_duplicate_key_policy::use_first:
            return {};
          case json_duplicate_key_policy::use_last:
            member.value = json_span{value.begin, value.end, value.valid};
            return {};
          case json_duplicate_key_policy::reject:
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

error json_reader::scan_array(json_span span, vector<json_span>& elements,
                              std::size_t depth) const {
  vector<parsed_json_span> parsed_elements{memory::allocator<parsed_json_span>{scratch_resource_}};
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

error json_reader::scan_dictionary(json_span span, vector<dictionary_entry>& entries,
                                   std::size_t depth) const {
  vector<json_span> elements{memory::allocator<json_span>{scratch_resource_}};
  error status = scan_array(span, elements, depth);
  if (status) {
    return status;
  }

  entries.reserve(elements.size());
  for (json_span entry_span : elements) {
    vector<json_span> pair{memory::allocator<json_span>{scratch_resource_}};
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

error json_reader::read_string_span(json_span span, string& value) const {
  core::string decoded;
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

error json_reader::read_number_span(json_span span, bool& floating, std::string_view& value) const {
  json_span_cursor cursor{text_, options_, span.begin, span.end, scratch_resource_};
  return cursor.read_number(floating, value);
}

std::size_t json_reader::current_container_depth() const noexcept {
  return object_stack_.size() + array_stack_.size() + dictionary_stack_.size();
}

} // namespace caors::serialization
