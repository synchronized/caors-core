// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/call/detail/argument_conversion.h"
#include "caors/meta/call/detail/exact_argument.h"

#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename Parameter>
[[nodiscard]] argument_match_rank argument_rank(const argument& value,
                                                argument_resolution_options options) noexcept {
  if (argument_matches<Parameter>(value)) {
    return argument_match_rank::exact;
  }

  if constexpr (!std::is_reference_v<Parameter>) {
    const bool allow_custom = options.allow_custom_conversions;
    options.allow_custom_conversions = false;
    if (try_convert_argument<Parameter>(value, options).has_value()) {
      return argument_match_rank::conversion;
    }
    if (allow_custom && value && value.get_type()) {
      const auto source = value.get_type();
      const auto target = resolve_native_type<std::remove_cvref_t<Parameter>>(
          options.context ? options.context : type_access::registry_of(source));
      if (source.capability<cap::argument_conversion>().can_convert(target))
        return argument_match_rank::conversion;
    }
  }

  return argument_match_rank::none;
}

template <typename Parameter>
[[nodiscard]] argument prepare_argument(const argument& value, argument_resolution_options options,
                                        caors::containers::vector<any>& owners,
                                        std::size_t capacity) {
  if (argument_matches<Parameter>(value)) {
    return value;
  }

  if constexpr (!std::is_reference_v<Parameter>) {
    if (auto converted = try_convert_argument<Parameter>(value, options)) {
      // 首次转换时预留全部位置，后续插入不会移动已借用的内联对象。
      owners.reserve(capacity);
      owners.push_back(std::move(*converted));
      return move_arg(owners.back());
    }
  }

  return {};
}

// 空参数包展开后不会访问匹配选项或游标。
template <typename... Arguments>
[[nodiscard]] argument_match_rank
arguments_rank(std::span<const argument> arguments,
               [[maybe_unused]] argument_resolution_options options = {}) noexcept {
  if (arguments.size() != sizeof...(Arguments)) {
    return argument_match_rank::none;
  }

  argument_match_rank result = argument_match_rank::exact;
  [[maybe_unused]] std::size_t index = 0;
  (([&] {
     const argument_match_rank rank = argument_rank<Arguments>(arguments[index++], options);
     if (rank == argument_match_rank::none) {
       result = argument_match_rank::none;
     } else if (rank == argument_match_rank::conversion && result == argument_match_rank::exact) {
       result = argument_match_rank::conversion;
     }
   }()),
   ...);

  return result;
}

template <typename... Arguments>
[[nodiscard]] caors::containers::vector<argument>
prepare_arguments(std::span<const argument> arguments, caors::containers::vector<any>& owners,
                  argument_resolution_options options = {}) {
  if (arguments.size() != sizeof...(Arguments)) {
    return {};
  }

  caors::containers::vector<argument> result{memory::allocator<argument>{options.scratch_resource}};
  result.reserve(sizeof...(Arguments));
  [[maybe_unused]] std::size_t index = 0;
  bool succeeded = true;
  (([&] {
     argument prepared =
         prepare_argument<Arguments>(arguments[index++], options, owners, arguments.size());
     if (!prepared) {
       succeeded = false;
       return;
     }

     result.push_back(std::move(prepared));
   }()),
   ...);

  return succeeded ? std::move(result)
                   : caors::containers::vector<argument>{
                         memory::allocator<argument>{options.scratch_resource}};
}

} // namespace caors::meta::detail
