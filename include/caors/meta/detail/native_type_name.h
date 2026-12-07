// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/string_name.h"
#include "caors/identity/declared/type_name.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/traits.h"
#include "caors/meta/cap/variant/traits.h"

#include "caors/config.h"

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

/** @brief 取得原生描述的默认名称。优先使用显式声明，缺少组成名称时返回空名称。 */
template <typename T>
[[nodiscard]] result<string_name, std::error_code> native_type_name() noexcept {
  static constinit std::atomic<string_name> cached{};
  if (auto name = cached.load(std::memory_order_relaxed))
    return name;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto name = string_name::try_intern(native_type_name_text<T>());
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
