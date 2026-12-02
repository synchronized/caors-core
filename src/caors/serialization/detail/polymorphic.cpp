// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "polymorphic.h"
#include "caors/serialization/error.h"

#include "caors/meta/query.h"

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace caors::serialization::detail {

namespace {

[[nodiscard]] base::string_name default_polymorphic_type_field() {
  return base::string_name{"$type"};
}

[[nodiscard]] base::string_name default_polymorphic_value_field() {
  return base::string_name{"$value"};
}

[[nodiscard]] base::string_name default_polymorphic_type_name_field() {
  return base::string_name{"$type_name"};
}

} // namespace

base::string_name polymorphic_type_field(const serialization::context& context) {
  return context.config.polymorphic.type_field ? context.config.polymorphic.type_field
                                               : default_polymorphic_type_field();
}

base::string_name polymorphic_value_field(const serialization::context& context) {
  return context.config.polymorphic.value_field ? context.config.polymorphic.value_field
                                                : default_polymorphic_value_field();
}

base::string_name polymorphic_type_name_field(const serialization::context& context) {
  return context.config.polymorphic.type_name_field ? context.config.polymorphic.type_name_field
                                                    : default_polymorphic_type_name_field();
}

bool is_polymorphic_envelope(const core::value& source,
                             const serialization::context& context) noexcept {
  const core::record_field* type_member = source.find_field(polymorphic_type_field(context).view());
  const core::record_field* value_member =
      source.find_field(polymorphic_value_field(context).view());
  return type_member != nullptr && type_member->content.as_string() && value_member != nullptr;
}

result<type_guid> read_polymorphic_type_guid(const core::value& envelope,
                                             const serialization::context& context) {
  if (!envelope.as_record()) {
    return caors::unexpected{caors::error{errc::invalid_argument}};
  }

  const core::record_field* type_member =
      envelope.find_field(polymorphic_type_field(context).view());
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
                                          const serialization::context& context) noexcept {
  const core::record_field* value_member =
      envelope.find_field(polymorphic_value_field(context).view());
  return value_member != nullptr ? &value_member->content : nullptr;
}

result<meta::type> resolve_polymorphic_meta_type(const serialization::context& context,
                                                 type_id declared_base, type_guid dynamic_guid) {
  if (!declared_base || !dynamic_guid) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  const meta::type dynamic_type = meta::find(context.effective_type_context(), dynamic_guid);
  if (!dynamic_type) {
    return caors::unexpected{caors::error{errc::missing_type}};
  }

  if (!meta::is_a(context.effective_type_context(), dynamic_type.id(), declared_base)) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  return dynamic_type;
}

value_result make_polymorphic_envelope(type_guid guid, base::string_name type_name,
                                       core::value stored_value,
                                       const serialization::context& context) {
  if (!guid) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  vector<core::record_field> members;
  members.reserve(context.config.polymorphic.write_type_name && type_name ? 3 : 2);
  std::array<char, guid::text_size> buffer;
  members.push_back(core::record_field{
      base::string{polymorphic_type_field(context).view()},
      core::value(guid.value.format_to(buffer)),
  });
  if (context.config.polymorphic.write_type_name && type_name) {
    members.push_back(core::record_field{
        base::string{polymorphic_type_name_field(context).view()},
        core::value(type_name.view()),
    });
  }
  members.push_back(core::record_field{
      base::string{polymorphic_value_field(context).view()},
      std::move(stored_value),
  });

  return core::value::record({}, members);
}

value_result make_polymorphic_envelope(const meta::type& dynamic_type, core::value stored_value,
                                       const serialization::context& context) {
  return make_polymorphic_envelope(dynamic_type.guid(), dynamic_type.name(),
                                   std::move(stored_value), context);
}

} // namespace caors::serialization::detail
