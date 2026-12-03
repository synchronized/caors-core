// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"

#include "detail/internal.h"

namespace caors::serialization {

error write_value_to(field_writer& writer, const core::value& value) {
  switch (value.kind()) {
  case core::value_kind::null:
    return writer.write_null();
  case core::value_kind::boolean:
    return writer.write_bool(*value.get_if<bool>());
  case core::value_kind::int64:
    return writer.write_i64(*value.get_if<std::int64_t>());
  case core::value_kind::uint64:
    return writer.write_u64(*value.get_if<std::uint64_t>());
  case core::value_kind::float32:
    return writer.write_f64(*value.get_if<float>());
  case core::value_kind::float64:
    return writer.write_f64(*value.get_if<double>());
  case core::value_kind::string:
    return writer.write_string(*value.as_string());
  case core::value_kind::sequence: {
    if (value.as_sequence()->mode != core::sequence_mode::positional)
      return errc::unsupported;
    error status = writer.begin_array(value.as_sequence()->elements.size());
    if (status) {
      return status;
    }

    std::size_t index = 0;
    for (const auto& element : value.as_sequence()->elements) {
      status = writer.begin_element(index);
      if (status) {
        return status;
      }

      status = write_value_to(writer, element.content);
      if (status) {
        return status;
      }

      status = writer.end_element();
      if (status) {
        return status;
      }

      ++index;
    }

    return writer.end_array();
  }
  case core::value_kind::map: {
    error status = writer.begin_dictionary(value.as_map()->entries.size());
    if (status) {
      return status;
    }

    std::size_t index = 0;
    for (const core::map_entry& entry : value.as_map()->entries) {
      status = writer.begin_entry(index);
      if (status) {
        return status;
      }

      status = writer.begin_key();
      if (status) {
        return status;
      }

      status = write_value_to(writer, entry.key);
      if (status) {
        return status;
      }

      status = writer.end_key();
      if (status) {
        return status;
      }

      status = writer.begin_value();
      if (status) {
        return status;
      }

      status = write_value_to(writer, entry.content);
      if (status) {
        return status;
      }

      status = writer.end_value();
      if (status) {
        return status;
      }

      status = writer.end_entry();
      if (status) {
        return status;
      }

      ++index;
    }

    return writer.end_dictionary();
  }
  case core::value_kind::record: {
    if (value.as_record()->type)
      return errc::unsupported;
    error status = writer.begin_object();
    if (status) {
      return status;
    }

    for (const auto& member : value.as_record()->fields) {
      const field_schema field{make_field(member.name)};
      status = serialization::detail::validate_field_for_writer(field, writer.features());
      if (status) {
        return status;
      }

      status = writer.begin_field(field);
      if (status) {
        return status;
      }

      status = write_value_to(writer, member.content);
      if (status) {
        return status;
      }

      status = writer.end_field();
      if (status) {
        return status;
      }
    }

    return writer.end_object();
  }
  default:
    return {errc::unsupported};
  }
}

} // namespace caors::serialization
