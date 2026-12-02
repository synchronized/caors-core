// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/reader.h"
#include "caors/serialization/writer.h"

namespace caors::serialization {

writer::~writer() = default;

error writer::begin_dictionary(std::size_t) { return {errc::unsupported}; }

error writer::begin_entry(std::size_t) { return {errc::unsupported}; }

error writer::begin_key() { return {errc::unsupported}; }

error writer::end_key() { return {errc::unsupported}; }

error writer::begin_value() { return {errc::unsupported}; }

error writer::end_value() { return {errc::unsupported}; }

error writer::end_entry() { return {errc::unsupported}; }

error writer::end_dictionary() { return {errc::unsupported}; }

error writer::write_null() { return {errc::unsupported}; }

reader::~reader() = default;

result<std::string_view> reader::field_name_at(std::size_t) const {
  return unexpected{error{errc::unsupported}};
}

error reader::begin_dictionary(std::size_t&) { return {errc::unsupported}; }

error reader::begin_entry(std::size_t) { return {errc::unsupported}; }

error reader::begin_key() { return {errc::unsupported}; }

error reader::end_key() { return {errc::unsupported}; }

error reader::begin_value() { return {errc::unsupported}; }

error reader::end_value() { return {errc::unsupported}; }

error reader::end_entry() { return {errc::unsupported}; }

error reader::end_dictionary() { return {errc::unsupported}; }

bool reader::is_null() const noexcept { return false; }

bool reader::is_polymorphic_envelope(const serialization::context&) const noexcept { return false; }

error reader::read_polymorphic_type_guid(const serialization::context&, type_guid&) {
  return {errc::unsupported};
}

error reader::begin_polymorphic_value(const serialization::context&) { return {errc::unsupported}; }

error reader::end_polymorphic_value() { return {errc::unsupported}; }

} // namespace caors::serialization
