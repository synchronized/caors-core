// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/detail/argument_conversion.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/property.h"

namespace caors::meta::detail {
[[nodiscard]] inline bool
try_set_enum_from_argument(const cap::enumeration_facade& capability,
                           const cap::enumeration_view<cap::access::read_write>& target,
                           const argument& argument_value) {
  const std::optional<std::string_view> text = detail::try_get_argument_string_view(argument_value);
  if (text.has_value()) {
    if (const auto* entry = capability.find(*text))
      return target.write(entry->value);

    if (capability.is_signed()) {
      std::int64_t parsed = 0;
      return detail::parse_integral_argument(*text, parsed) && target.write(parsed);
    }

    std::uint64_t parsed = 0;
    return detail::parse_integral_argument(*text, parsed) && target.write(parsed);
  }

  if (capability.is_signed()) {
    if (auto converted = detail::try_convert_numeric_argument<std::int64_t>(argument_value)) {
      const std::int64_t* value = converted->try_cast<const std::int64_t>();
      return value != nullptr && target.write(*value);
    }
  } else if (auto converted = detail::try_convert_numeric_argument<std::uint64_t>(argument_value)) {
    const std::uint64_t* value = converted->try_cast<const std::uint64_t>();
    return value != nullptr && target.write(*value);
  }

  return false;
}

[[nodiscard]] inline std::optional<any> try_make_converted_enum_property_any(meta::type expected,
                                                                             const any& source) {
  const auto capability = expected.capability<cap::enumeration>();
  if (!capability) {
    return std::nullopt;
  }

  argument argument_value = arg(source.borrow());
  if (!argument_value) {
    return std::nullopt;
  }

  any target = any::default_construct(expected);
  auto view = capability.bind<cap::access::read_write>(target.borrow());
  if (!view || !try_set_enum_from_argument(capability, *view, argument_value)) {
    return std::nullopt;
  }

  return target;
}

// 归属属性的模块解析具体原生类型，插件可保留自己的文本和数值类型编号。
template <class T>
[[nodiscard]] CAORS_LOCAL std::optional<any> convert_property(type expected, const any& source,
                                                              property_write_options options) {
  if (auto converted = try_make_converted_enum_property_any(expected, source))
    return converted;
  constexpr bool numeric = std::is_arithmetic_v<T> && !std::is_same_v<T, wchar_t> &&
                           !std::is_same_v<T, char8_t> && !std::is_same_v<T, char16_t> &&
                           !std::is_same_v<T, char32_t>;
  if constexpr (numeric || std::is_same_v<T, identity::string_name> ||
                std::is_same_v<T, containers::string> || std::is_same_v<T, std::string> ||
                std::is_same_v<T, std::string_view> || std::is_same_v<T, identity::guid>) {
    return try_convert_argument<T>(arg(source.borrow()), options.conversion_policy,
                                   options.allow_custom_conversions,
                                   type_access::registry_of(expected));
  } else {
    return std::nullopt;
  }
}
} // namespace caors::meta::detail
