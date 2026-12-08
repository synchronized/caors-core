// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/detail/field_reader.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/error.h"

namespace caors::serialization {

field_writer::~field_writer() = default;

error field_writer::write_null() { return {errc::unsupported}; }

field_reader::~field_reader() = default;

result<std::string_view> field_reader::field_name_at(std::size_t) const {
  return unexpected{error{errc::unsupported}};
}

bool field_reader::is_null() const noexcept { return false; }

} // namespace caors::serialization
