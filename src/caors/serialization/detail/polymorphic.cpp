// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "polymorphic.h"
#include "caors/serialization/error.h"

#include <optional>
#include <string_view>

namespace caors::serialization::detail {

base::string_name polymorphic_type_field(const polymorphic_options& options) {
  return options.type_field ? options.type_field : base::string_name{"$type"};
}

base::string_name polymorphic_value_field(const polymorphic_options& options) {
  return options.value_field ? options.value_field : base::string_name{"$value"};
}

bool is_polymorphic_envelope(const core::value& source,
                             const polymorphic_options& options) noexcept {
  const core::record_field* type_member = source.find_field(polymorphic_type_field(options).view());
  const core::record_field* value_member =
      source.find_field(polymorphic_value_field(options).view());
  return type_member != nullptr && type_member->content.as_string() && value_member != nullptr;
}

result<type_guid> read_polymorphic_type_guid(const core::value& envelope,
                                             const polymorphic_options& options) {
  if (!envelope.as_record()) {
    return caors::unexpected{caors::error{errc::invalid_argument}};
  }

  const core::record_field* type_member =
      envelope.find_field(polymorphic_type_field(options).view());
  if (type_member == nullptr || !type_member->content.as_string()) {
    return caors::unexpected{caors::error{errc::not_found}};
  }

  const string& text = *type_member->content.as_string();
  const std::optional<guid> parsed = guid::parse(std::string_view{text.data(), text.size()});
  if (!parsed.has_value()) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  type_guid result{*parsed};
  if (!result) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  return result;
}

const core::value* read_polymorphic_value(const core::value& envelope,
                                          const polymorphic_options& options) noexcept {
  const core::record_field* value_member =
      envelope.find_field(polymorphic_value_field(options).view());
  return value_member != nullptr ? &value_member->content : nullptr;
}

} // namespace caors::serialization::detail
