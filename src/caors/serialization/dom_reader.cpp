// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/dom_reader.h"
#include "caors/serialization/error.h"

#include "detail/polymorphic.h"

namespace caors::serialization {
field_value_reader::field_value_reader(const core::value& value,
                                       memory::memory_resource* scratch_resource) noexcept
    : root_(&value), object_stack_(memory::allocator<const core::value*>{scratch_resource}),
      current_members_(memory::allocator<const core::record_field*>{scratch_resource}),
      array_stack_(memory::allocator<const core::value*>{scratch_resource}),
      current_elements_(memory::allocator<const core::value*>{scratch_resource}),
      dictionary_stack_(memory::allocator<dictionary_context>{scratch_resource}),
      polymorphic_values_(memory::allocator<const core::value*>{scratch_resource}),
      selected_(memory::allocator<const core::value*>{scratch_resource}) {}

format_features field_value_reader::features() const noexcept {
  return format_features::named_fields | format_features::self_describing;
}

error field_value_reader::begin_object(std::size_t) {
  const core::value* object = current_value();
  if (object == nullptr || object->kind() != core::value_kind::record) {
    return {errc::invalid_argument};
  }

  object_stack_.push_back(object);
  current_members_.push_back(nullptr);
  return {};
}

const core::record_field* field_value_reader::find_member(const field_schema& field) const {
  if (object_stack_.empty()) {
    return nullptr;
  }

  const auto* object = object_stack_.back();
  const auto name = field.serialized_name.empty() ? field.field_name : field.serialized_name;
  return object->find_field(name.view());
}

const core::value* field_value_reader::current_value() const noexcept {
  return selected_.empty() ? root_ : selected_.back();
}

result<std::string_view> field_value_reader::field_name_at(std::size_t index) const {
  if (object_stack_.empty() || index >= object_stack_.back()->as_record()->fields.size())
    return unexpected{error{errc::not_found}};
  return std::string_view{object_stack_.back()->as_record()->fields[index].name};
}

error field_value_reader::begin_field(const field_schema& field) {
  if (object_stack_.empty() || current_members_.empty() || current_members_.back() != nullptr) {
    return {errc::invalid_argument};
  }

  current_members_.back() = find_member(field);
  if (current_members_.back() == nullptr) {
    return {errc::not_found};
  }

  selected_.push_back(&current_members_.back()->content);
  return {};
}

error field_value_reader::begin_array(std::size_t& size) {
  const core::value* array = current_value();
  if (array == nullptr || array->kind() != core::value_kind::sequence) {
    return {errc::invalid_argument};
  }

  array_stack_.push_back(array);
  current_elements_.push_back(nullptr);
  size = array->as_sequence()->elements.size();
  return {};
}

error field_value_reader::begin_element(std::size_t index) {
  if (array_stack_.empty() || current_elements_.empty() || current_elements_.back() != nullptr) {
    return {errc::invalid_argument};
  }

  const core::value* array = array_stack_.back();
  if (array == nullptr || array->kind() != core::value_kind::sequence ||
      index >= array->as_sequence()->elements.size()) {
    return {errc::invalid_argument};
  }

  current_elements_.back() = &array->as_sequence()->elements[index].content;
  selected_.push_back(current_elements_.back());
  return {};
}

error field_value_reader::begin_dictionary(std::size_t& size) {
  const core::value* dictionary = current_value();
  if (dictionary == nullptr || (dictionary->kind() != core::value_kind::map &&
                                dictionary->kind() != core::value_kind::sequence)) {
    return {errc::invalid_argument};
  }

  size = dictionary->kind() == core::value_kind::map ? dictionary->as_map()->entries.size()
                                                     : dictionary->as_sequence()->elements.size();
  dictionary_stack_.push_back(dictionary_context{dictionary, nullptr, nullptr, nullptr});
  return {};
}

error field_value_reader::begin_entry(std::size_t index) {
  if (dictionary_stack_.empty()) {
    return {errc::invalid_argument};
  }

  dictionary_context& context = dictionary_stack_.back();
  if (context.entry != nullptr || context.pair != nullptr || context.current != nullptr) {
    return {errc::invalid_argument};
  }

  if (context.source->kind() == core::value_kind::map) {
    if (index >= context.source->as_map()->entries.size()) {
      return {errc::invalid_argument};
    }

    context.entry = &context.source->as_map()->entries[index];
    return {};
  }

  if (index >= context.source->as_sequence()->elements.size()) {
    return {errc::invalid_argument};
  }

  const core::value& pair = context.source->as_sequence()->elements[index].content;
  if (pair.kind() != core::value_kind::sequence || pair.as_sequence()->elements.size() != 2) {
    return {errc::invalid_argument};
  }

  context.pair = &pair;
  return {};
}

error field_value_reader::begin_key() {
  if (dictionary_stack_.empty()) {
    return {errc::invalid_argument};
  }

  dictionary_context& context = dictionary_stack_.back();
  if (context.current != nullptr || (context.entry == nullptr && context.pair == nullptr)) {
    return {errc::invalid_argument};
  }

  context.current = context.entry != nullptr ? &context.entry->key
                                             : &context.pair->as_sequence()->elements[0].content;
  selected_.push_back(context.current);
  return {};
}

error field_value_reader::end_key() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().current == nullptr ||
      selected_.empty() || selected_.back() != dictionary_stack_.back().current) {
    return {errc::invalid_argument};
  }

  dictionary_stack_.back().current = nullptr;
  selected_.pop_back();
  return {};
}

error field_value_reader::begin_value() {
  if (dictionary_stack_.empty()) {
    return {errc::invalid_argument};
  }

  dictionary_context& context = dictionary_stack_.back();
  if (context.current != nullptr || (context.entry == nullptr && context.pair == nullptr)) {
    return {errc::invalid_argument};
  }

  context.current = context.entry != nullptr ? &context.entry->content
                                             : &context.pair->as_sequence()->elements[1].content;
  selected_.push_back(context.current);
  return {};
}

error field_value_reader::end_value() {
  if (dictionary_stack_.empty() || dictionary_stack_.back().current == nullptr ||
      selected_.empty() || selected_.back() != dictionary_stack_.back().current) {
    return {errc::invalid_argument};
  }

  dictionary_stack_.back().current = nullptr;
  selected_.pop_back();
  return {};
}

error field_value_reader::end_entry() {
  if (dictionary_stack_.empty()) {
    return {errc::invalid_argument};
  }

  dictionary_context& context = dictionary_stack_.back();
  if (context.current != nullptr || (context.entry == nullptr && context.pair == nullptr)) {
    return {errc::invalid_argument};
  }

  context.entry = nullptr;
  context.pair = nullptr;
  return {};
}

error field_value_reader::end_dictionary() {
  if (dictionary_stack_.empty()) {
    return {errc::invalid_argument};
  }

  const dictionary_context& context = dictionary_stack_.back();
  if (context.current != nullptr || context.entry != nullptr || context.pair != nullptr) {
    return {errc::invalid_argument};
  }

  dictionary_stack_.pop_back();
  return {};
}

error field_value_reader::read_bool(bool& value) {
  const core::value* current = current_value();
  if (current == nullptr || current->kind() != core::value_kind::boolean) {
    return {errc::invalid_type};
  }

  value = *current->get_if<bool>();
  return {};
}

error field_value_reader::read_i64(std::int64_t& value) {
  const core::value* current = current_value();
  if (current == nullptr || current->kind() != core::value_kind::int64) {
    return {errc::invalid_type};
  }

  value = *current->get_if<std::int64_t>();
  return {};
}

error field_value_reader::read_u64(std::uint64_t& value) {
  const core::value* current = current_value();
  if (current == nullptr || current->kind() != core::value_kind::uint64) {
    return {errc::invalid_type};
  }

  value = *current->get_if<std::uint64_t>();
  return {};
}

error field_value_reader::read_f64(double& value) {
  const core::value* current = current_value();
  if (current && current->get_if<float>()) {
    value = *current->get_if<float>();
    return {};
  }
  if (current == nullptr || current->kind() != core::value_kind::float64) {
    return {errc::invalid_type};
  }

  value = *current->get_if<double>();
  return {};
}

error field_value_reader::read_string(core::string& value) {
  const core::value* current = current_value();
  if (current == nullptr || current->kind() != core::value_kind::string) {
    return {errc::invalid_type};
  }

  value = *current->as_string();
  return {};
}

bool field_value_reader::is_null() const noexcept {
  const core::value* current = current_value();
  return current != nullptr && current->kind() == core::value_kind::null;
}

bool field_value_reader::is_polymorphic_envelope(
    const serialization::context& context) const noexcept {
  const core::value* current = current_value();
  return current != nullptr && detail::is_polymorphic_envelope(*current, context);
}

error field_value_reader::read_polymorphic_type_guid(const serialization::context& context,
                                                     type_guid& value) {
  const core::value* current = current_value();
  if (current == nullptr) {
    return {errc::unsupported};
  }

  result<type_guid> parsed = detail::read_polymorphic_type_guid(*current, context);
  if (parsed.failed()) {
    return parsed.error();
  }

  value = *parsed;
  return {};
}

error field_value_reader::begin_polymorphic_value(const serialization::context& context) {
  const core::value* current = current_value();
  if (current == nullptr || !detail::is_polymorphic_envelope(*current, context)) {
    return {errc::invalid_argument};
  }

  const core::value* value = detail::read_polymorphic_value(*current, context);
  if (value == nullptr) {
    return {errc::not_found};
  }

  polymorphic_values_.push_back(value);
  selected_.push_back(value);
  return {};
}

error field_value_reader::end_polymorphic_value() {
  if (polymorphic_values_.empty() || selected_.empty() ||
      selected_.back() != polymorphic_values_.back()) {
    return {errc::invalid_argument};
  }

  polymorphic_values_.pop_back();
  selected_.pop_back();
  return {};
}

error field_value_reader::end_element() {
  if (current_elements_.empty() || current_elements_.back() == nullptr || selected_.empty() ||
      selected_.back() != current_elements_.back()) {
    return {errc::invalid_argument};
  }

  current_elements_.back() = nullptr;
  selected_.pop_back();
  return {};
}

error field_value_reader::end_array() {
  if (array_stack_.empty() || current_elements_.empty() || current_elements_.back() != nullptr) {
    return {errc::invalid_argument};
  }

  array_stack_.pop_back();
  current_elements_.pop_back();
  return {};
}

error field_value_reader::end_field() {
  if (current_members_.empty() || current_members_.back() == nullptr || selected_.empty() ||
      selected_.back() != &current_members_.back()->content) {
    return {errc::invalid_argument};
  }

  current_members_.back() = nullptr;
  selected_.pop_back();
  return {};
}

error field_value_reader::end_object() {
  if (object_stack_.empty() || current_members_.empty() || current_members_.back() != nullptr) {
    return {errc::invalid_argument};
  }

  object_stack_.pop_back();
  current_members_.pop_back();
  return {};
}

} // namespace caors::serialization
