// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/detail/call/argument_conversion.h"
#include "caors/meta/detail/call/exact_argument.h"
#include "caors/meta/detail/method/ops.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

// 一条原生方法签名共享的匹配与准备操作，由 method_ops 保存入口。
template <typename... Parameters> struct method_arguments {
  [[nodiscard]] static argument_match_rank
  rank(std::span<const argument> arguments, [[maybe_unused]] argument_resolution_options options) {
    if (arguments.size() != sizeof...(Parameters))
      return argument_match_rank::none;
    auto result = argument_match_rank::exact;
    [[maybe_unused]] std::size_t index = 0;
    ((result = std::min(result, rank_one<Parameters>(arguments[index++], options))), ...);
    return result;
  }
  [[nodiscard]] static caors::containers::vector<argument>
  prepare(std::span<const argument> arguments, caors::containers::vector<any>& owners,
          argument_resolution_options options = {}) {
    if (arguments.size() != sizeof...(Parameters)) {
      return {};
    }

    caors::containers::vector<argument> result(
        0, memory::allocator<argument>{options.scratch_resource});
    result.reserve(sizeof...(Parameters));
    [[maybe_unused]] std::size_t index = 0;
    [[maybe_unused]] auto append = [&](argument prepared) {
      if (prepared)
        result.push_back(std::move(prepared));
    };
    (append(prepare_one<Parameters>(arguments[index++], options, owners, arguments.size())), ...);
    if (result.size() != sizeof...(Parameters))
      result.clear();
    return result;
  }

private:
  template <typename Parameter>
  [[nodiscard]] static argument_match_rank rank_one(const argument& value,
                                                    argument_resolution_options options) {
    if (argument_matches<Parameter>(value)) {
      return argument_match_rank::exact;
    }

    if constexpr (!std::is_reference_v<Parameter>) {
      if (try_convert_argument<Parameter>(value, options.conversion_policy, false, options.context,
                                          options.scratch_resource)) {
        return argument_match_rank::conversion;
      }
      if (options.allow_custom_conversions && value && value.get_type()) {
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
  [[nodiscard]] static argument
  prepare_one(const argument& value, argument_resolution_options options,
              caors::containers::vector<any>& owners, std::size_t capacity) {
    if (argument_matches<Parameter>(value)) {
      return value;
    }

    if constexpr (!std::is_reference_v<Parameter>) {
      if (auto converted = try_convert_argument<Parameter>(
              value, options.conversion_policy, options.allow_custom_conversions, options.context,
              options.scratch_resource)) {
        // 首次转换时预留全部位置，后续插入不会移动已借用的内联对象。
        owners.reserve(capacity);
        owners.push_back(std::move(*converted));
        return move_arg(owners.back());
      }
    }

    return {};
  }
};

} // namespace caors::meta::detail
