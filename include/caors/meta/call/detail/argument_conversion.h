// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"
#include "caors/containers/string.h"
#include "caors/meta/call/detail/argument_match.h"
#include "caors/meta/cap/argument_conversion.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/detail/type_view.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace caors::meta::detail {

template <typename Target, typename Source>
[[nodiscard]] consteval bool safe_numeric_conversion() noexcept {
  using target_type = std::remove_cv_t<std::remove_reference_t<Target>>;
  using source_type = std::remove_cv_t<std::remove_reference_t<Source>>;

  if constexpr (!std::is_arithmetic_v<target_type> || !std::is_arithmetic_v<source_type> ||
                std::is_same_v<target_type, bool> || std::is_same_v<source_type, bool>) {
    return false;
  } else if constexpr (std::is_same_v<target_type, source_type>) {
    return true;
  } else if constexpr (std::is_integral_v<source_type> && std::is_integral_v<target_type>) {
    if constexpr (std::is_signed_v<source_type> == std::is_signed_v<target_type>) {
      return std::numeric_limits<target_type>::digits >= std::numeric_limits<source_type>::digits;
    } else if constexpr (!std::is_signed_v<source_type> && std::is_signed_v<target_type>) {
      return std::numeric_limits<target_type>::digits > std::numeric_limits<source_type>::digits;
    } else {
      return false;
    }
  } else if constexpr (std::is_floating_point_v<source_type> &&
                       std::is_floating_point_v<target_type>) {
    return std::numeric_limits<target_type>::digits >= std::numeric_limits<source_type>::digits &&
           std::numeric_limits<target_type>::max_exponent >=
               std::numeric_limits<source_type>::max_exponent;
  } else if constexpr (std::is_integral_v<source_type> && std::is_floating_point_v<target_type>) {
    return std::numeric_limits<target_type>::digits >= std::numeric_limits<source_type>::digits;
  } else {
    return false;
  }
}

template <typename Target, typename Source>
[[nodiscard]] std::optional<any> try_convert_numeric_from(const argument& value, meta::type target,
                                                          memory::memory_resource* resource) {
  using target_type = std::remove_cv_t<std::remove_reference_t<Target>>;
  using source_type = std::remove_cv_t<std::remove_reference_t<Source>>;

  if constexpr (std::is_same_v<target_type, source_type>) {
    return std::nullopt;
  } else if constexpr (safe_numeric_conversion<target_type, source_type>()) {
    const source_type* source = value.template try_get<source_type>();
    if (source == nullptr) {
      return std::nullopt;
    }

    const target_type converted = static_cast<target_type>(*source);
    return any::copy_from_raw(target, &converted, resource);
  } else {
    return std::nullopt;
  }
}

template <typename Target>
[[nodiscard]] std::optional<any> try_convert_numeric_argument(const argument& value,
                                                              meta::type target,
                                                              memory::memory_resource* resource) {
  if (auto converted = try_convert_numeric_from<Target, char>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, signed char>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, unsigned char>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, short>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, unsigned short>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, int>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, unsigned int>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, long>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, unsigned long>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, long long>(value, target, resource)) {
    return converted;
  }
  if (auto converted =
          try_convert_numeric_from<Target, unsigned long long>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, float>(value, target, resource)) {
    return converted;
  }
  if (auto converted = try_convert_numeric_from<Target, double>(value, target, resource)) {
    return converted;
  }

  return std::nullopt;
}

template <typename Target>
[[nodiscard]] std::optional<any> try_convert_numeric_argument(const argument& value) {
  return try_convert_numeric_argument<Target>(
      value, resolve_native_type<Target>(type_access::registry_of(value.get_type())), nullptr);
}

[[nodiscard]] inline std::optional<std::string_view>
try_get_argument_string_view(const argument& value) noexcept {
  if (const auto* text = value.try_get<std::string_view>(); text != nullptr) {
    return *text;
  }
  if (const auto* text = value.try_get<containers::string>(); text != nullptr) {
    return std::string_view{text->data(), text->size()};
  }
  if (const auto* text = value.try_get<identity::string_name>(); text != nullptr) {
    return text->view();
  }

  return std::nullopt;
}

[[nodiscard]] inline bool parse_bool_argument(std::string_view text, bool& output) noexcept {
  if (text == "true" || text == "1") {
    output = true;
    return true;
  }
  if (text == "false" || text == "0") {
    output = false;
    return true;
  }

  return false;
}

template <typename Target>
[[nodiscard]] bool parse_integral_argument(std::string_view text, Target& output) noexcept {
  using value_type = std::remove_cv_t<std::remove_reference_t<Target>>;

  if constexpr (std::is_same_v<value_type, bool>) {
    return parse_bool_argument(text, output);
  } else if constexpr (std::is_signed_v<value_type>) {
    long long parsed = 0;
    const auto* first = text.data();
    const auto* last = text.data() + text.size();
    const auto [position, error] = std::from_chars(first, last, parsed, 10);
    if (error != std::errc{} || position != last ||
        parsed < static_cast<long long>(std::numeric_limits<value_type>::min()) ||
        parsed > static_cast<long long>(std::numeric_limits<value_type>::max())) {
      return false;
    }

    output = static_cast<value_type>(parsed);
    return true;
  } else {
    unsigned long long parsed = 0;
    const auto* first = text.data();
    const auto* last = text.data() + text.size();
    const auto [position, error] = std::from_chars(first, last, parsed, 10);
    if (error != std::errc{} || position != last ||
        parsed > static_cast<unsigned long long>(std::numeric_limits<value_type>::max())) {
      return false;
    }

    output = static_cast<value_type>(parsed);
    return true;
  }
}

template <typename Float>
inline constexpr bool floating_from_chars_supported = requires(
    const char* first, const char* last, Float& value) { std::from_chars(first, last, value); };

template <typename Target>
[[nodiscard]] bool parse_floating_argument(std::string_view text, Target& output) noexcept {
  // 使用依赖类型探测，避免某些 libc++ 的 long double 重载被显式删除。
  using parse_type =
      std::conditional_t<floating_from_chars_supported<long double>, long double, Target>;
  parse_type parsed = 0;
  if constexpr (requires { std::from_chars(text.data(), text.data() + text.size(), parsed); }) {
    const auto [position, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || position != text.data() + text.size())
      return false;
  } else {
    if (text.empty() || text.front() == '+')
      return false;
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      std::istringstream stream{std::string{text}};
      stream.imbue(std::locale::classic());
      stream >> std::noskipws >> parsed;
      if (stream.fail() || !stream.eof())
        return false;
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      return false;
    }
#endif
  }
  if (!std::isfinite(parsed) ||
      parsed < -static_cast<long double>(std::numeric_limits<Target>::max()) ||
      parsed > static_cast<long double>(std::numeric_limits<Target>::max())) {
    return false;
  }

  output = static_cast<Target>(parsed);
  return true;
}

template <typename Target>
[[nodiscard]] std::optional<any> try_parse_string_argument(const argument& value, meta::type target,
                                                           memory::memory_resource* resource) {
  using target_type = std::remove_cv_t<std::remove_reference_t<Target>>;
  const std::optional<std::string_view> text = try_get_argument_string_view(value);
  if (!text.has_value()) {
    return std::nullopt;
  }

  if constexpr (std::is_integral_v<target_type>) {
    target_type parsed{};
    if (!parse_integral_argument(*text, parsed)) {
      return std::nullopt;
    }

    return any::copy_from_raw(target, &parsed, resource);
  } else if constexpr (std::is_floating_point_v<target_type>) {
    target_type parsed{};
    if (!parse_floating_argument(*text, parsed)) {
      return std::nullopt;
    }

    return any::copy_from_raw(target, &parsed, resource);
  } else if constexpr (std::is_same_v<target_type, identity::string_name>) {
    const identity::string_name parsed{*text};
    return any::copy_from_raw(target, &parsed, resource);
  } else if constexpr (std::is_same_v<target_type, containers::string>) {
    const containers::string parsed{*text};
    return any::copy_from_raw(target, &parsed, resource);
  } else if constexpr (std::is_same_v<target_type, std::string>) {
    const std::string parsed{*text};
    return any::copy_from_raw(target, &parsed, resource);
  } else if constexpr (std::is_same_v<target_type, identity::guid>) {
    const std::optional<identity::guid> parsed = identity::guid::parse(*text);
    return parsed.has_value() ? std::optional<any>{any::copy_from_raw(target, &*parsed, resource)}
                              : std::nullopt;
  } else if constexpr (std::is_enum_v<target_type>) {
    const auto facade = target.capability<cap::enumeration>();
    target_type parsed{};
    auto view = facade.template bind<cap::access::read_write>(meta::make_any_ref(target, parsed));
    if (!view)
      return std::nullopt;
    cap::enumeration_number number;
    if (const auto* entry = facade.find(*text)) {
      number = entry->value;
    } else {
      using underlying = std::underlying_type_t<target_type>;
      underlying raw{};
      if (!parse_integral_argument(*text, raw))
        return std::nullopt;
      using canonical =
          std::conditional_t<std::is_signed_v<underlying>, std::int64_t, std::uint64_t>;
      number = static_cast<canonical>(raw);
    }
    if (!view->write(number))
      return std::nullopt;
    return any::copy_from_raw(target, &parsed, resource);
  } else {
    return std::nullopt;
  }
}

[[nodiscard]] inline std::optional<any> try_convert_custom_argument(const argument& value,
                                                                    meta::type target) {
  const auto source = value.get_type();
  if (!value || !source)
    return std::nullopt;

  any converted = source.capability<cap::argument_conversion>().convert(value, target);
  if (!converted)
    return std::nullopt;
  return converted;
}

template <typename Target>
[[nodiscard]] std::optional<any> try_convert_argument(const argument& value,
                                                      argument_resolution_options options) {
  using value_type = std::remove_cvref_t<Target>;
  if constexpr (std::is_reference_v<Target>) {
    return std::nullopt;
  } else {
    if (options.conversion_policy == argument_conversion_policy::exact_only &&
        !options.allow_custom_conversions)
      return std::nullopt;
    const auto target = resolve_native_type<value_type>(
        options.context ? options.context : type_access::registry_of(value.get_type()));
    if constexpr (std::is_arithmetic_v<value_type>) {
      if (options.conversion_policy == argument_conversion_policy::numeric_safe) {
        if (auto converted =
                try_convert_numeric_argument<value_type>(value, target, options.scratch_resource)) {
          return converted;
        }
      }
    }

    if (options.conversion_policy == argument_conversion_policy::string_parse) {
      if (auto converted =
              try_parse_string_argument<value_type>(value, target, options.scratch_resource)) {
        return converted;
      }
    }

    if (options.allow_custom_conversions) {
      if (auto converted = try_convert_custom_argument(value, target)) {
        return converted;
      }
    }

    return std::nullopt;
  }
}

template <typename Target>
[[nodiscard]] std::optional<any>
try_convert_argument(const argument& value, argument_conversion_policy policy,
                     bool allow_custom_conversions, const registry* context) {
  argument_resolution_options options{{}, context};
  options.conversion_policy = policy;
  options.allow_custom_conversions = allow_custom_conversions;
  return try_convert_argument<Target>(value, options);
}

} // namespace caors::meta::detail
