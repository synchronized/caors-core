// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/detail/field_reader.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/error.h"

namespace caors::serialization {

field_writer::~field_writer() = default;

error field_writer::begin_dictionary(std::size_t) { return {errc::unsupported}; }

error field_writer::begin_entry(std::size_t) { return {errc::unsupported}; }

error field_writer::begin_key() { return {errc::unsupported}; }

error field_writer::end_key() { return {errc::unsupported}; }

error field_writer::begin_value() { return {errc::unsupported}; }

error field_writer::end_value() { return {errc::unsupported}; }

error field_writer::end_entry() { return {errc::unsupported}; }

error field_writer::end_dictionary() { return {errc::unsupported}; }

error field_writer::write_null() { return {errc::unsupported}; }

field_reader::~field_reader() = default;

result<std::string_view> field_reader::field_name_at(std::size_t) const {
  return unexpected{error{errc::unsupported}};
}

error field_reader::begin_dictionary(std::size_t&) { return {errc::unsupported}; }

error field_reader::begin_entry(std::size_t) { return {errc::unsupported}; }

error field_reader::begin_key() { return {errc::unsupported}; }

error field_reader::end_key() { return {errc::unsupported}; }

error field_reader::begin_value() { return {errc::unsupported}; }

error field_reader::end_value() { return {errc::unsupported}; }

error field_reader::end_entry() { return {errc::unsupported}; }

error field_reader::end_dictionary() { return {errc::unsupported}; }

bool field_reader::is_null() const noexcept { return false; }

bool field_reader::is_polymorphic_envelope(const serialization::context&) const noexcept {
  return false;
}

error field_reader::read_polymorphic_type_guid(const serialization::context&, type_guid&) {
  return {errc::unsupported};
}

error field_reader::begin_polymorphic_value(const serialization::context&) {
  return {errc::unsupported};
}

error field_reader::end_polymorphic_value() { return {errc::unsupported}; }

} // namespace caors::serialization
