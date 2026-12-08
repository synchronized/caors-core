// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/string_name.h"
#include "caors/identity/type_name.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/traits.h"
#include "caors/meta/cap/variant/traits.h"
#include "caors/meta/error.h"

#include "caors/base/config.h"

#include <atomic>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename T> [[nodiscard]] std::string native_type_name_text();

template <typename... Args>
std::string compose_type_name(std::string_view prefix, std::optional<std::size_t> extent = {}) {
  if (prefix.empty())
    return {};
  std::string text{prefix};
  text += '<';
  std::string_view separator;
  for (const auto& argument :
       std::initializer_list<std::string>{native_type_name_text<Args>()...}) {
    if (argument.empty())
      return {};
    text += separator;
    text += argument;
    separator = ",";
  }
  if (extent) {
    text += separator;
    text += std::to_string(*extent);
  }
  text += '>';
  return text;
}

template <template <std::size_t> class Element, std::size_t... I>
std::string indexed_type_name(std::string_view prefix, std::index_sequence<I...>) {
  return compose_type_name<Element<I>...>(prefix);
}

template <typename T> [[nodiscard]] std::string native_type_name_text() {
  using type = std::remove_cvref_t<T>;
  if (const auto declared = identity::declared_type_name<type>(); !declared.empty())
    return std::string{declared};

  if constexpr (std::is_pointer_v<type>) {
    auto name = native_type_name_text<std::remove_pointer_t<type>>();
    if (!name.empty())
      name += '*';
    return name;
  } else if constexpr (cap::sequence_traits<type>::enabled) {
    using traits = cap::sequence_traits<type>;
    std::optional<std::size_t> extent;
    if constexpr (requires { traits::fixed_size; })
      extent = traits::fixed_size;
    else if constexpr (requires { traits::inline_capacity; })
      extent = traits::inline_capacity;
    return compose_type_name<typename traits::element_type>(traits::type_name_prefix(), extent);
  } else if constexpr (cap::set_traits<type>::is_set) {
    using traits = cap::set_traits<type>;
    return compose_type_name<typename traits::element_type>(traits::type_name_prefix());
  } else if constexpr (cap::associative_traits<type>::is_associative) {
    using traits = cap::associative_traits<type>;
    return compose_type_name<typename traits::key_type, typename traits::mapped_type>(
        traits::type_name_prefix());
  } else if constexpr (cap::pair_traits<type>::is_pair) {
    using traits = cap::pair_traits<type>;
    return compose_type_name<typename traits::first_type, typename traits::second_type>(
        traits::type_name_prefix());
  } else if constexpr (cap::tuple_traits<type>::is_tuple) {
    using traits = cap::tuple_traits<type>;
    return indexed_type_name<traits::template element_type>(
        traits::type_name_prefix(), std::make_index_sequence<traits::size>{});
  } else if constexpr (cap::variant_traits<type>::is_variant) {
    using traits = cap::variant_traits<type>;
    return indexed_type_name<traits::template alternative_type>(
        traits::type_name_prefix(), std::make_index_sequence<traits::size>{});
  } else {
    return {};
  }
}

/** @brief 校验注册代给出的名称，或驻留原生默认名。缓存只保存与注册代无关的非空名称。 */
template <typename T>
[[nodiscard]] result<string_name, std::error_code>
resolve_native_name(string_name proposed) noexcept {
  const auto declared = identity::declared_type_name<T>();
  if (proposed) {
    if (!declared.empty() && proposed != declared)
      return unexpected{make_error_code(registration_errc::inconsistent_type)};
    return proposed;
  }
  static constinit std::atomic<string_name> cached{};
  if (auto name = cached.load(std::memory_order_relaxed))
    return name;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto name = declared.empty() ? string_name::try_intern(native_type_name_text<T>())
                                 : string_name::try_intern(declared);
    if (name && *name)
      cached.store(*name, std::memory_order_relaxed);
    return name;
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{std::make_error_code(std::errc::not_enough_memory)};
  }
#endif
}

} // namespace caors::meta::detail
