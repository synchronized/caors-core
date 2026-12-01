// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_VALUE_NUMERIC_H_
#define CAORS_CORE_VALUE_NUMERIC_H_

#include "caors/core/value/value.h"

#include <bit>
#include <cmath>
#include <limits>

namespace caors::core {

/** @brief 显式数值转换的失败原因。 */
enum class numeric_errc { wrong_kind, out_of_range, precision_loss, fractional, nonfinite };

namespace detail {
template <typename To, typename From> result<To, numeric_errc> exact_numeric(From source) {
  using limits = std::numeric_limits<To>;
  if constexpr (std::integral<From> && std::integral<To>) {
    if constexpr (std::signed_integral<From>) {
      if (source < 0) {
        if constexpr (std::unsigned_integral<To>)
          return unexpected{numeric_errc::out_of_range};
        else if (source < static_cast<std::int64_t>((limits::min)()))
          return unexpected{numeric_errc::out_of_range};
        else
          return static_cast<To>(source);
      }
    }
    if (static_cast<std::uint64_t>(source) > static_cast<std::uint64_t>((limits::max)()))
      return unexpected{numeric_errc::out_of_range};
  } else if constexpr (std::integral<From>) {
    auto magnitude = static_cast<std::uint64_t>(source);
    if constexpr (std::signed_integral<From>) {
      if (source < 0)
        magnitude = std::uint64_t{} - magnitude;
    }
    // 去掉低位的零后，剩余有效位必须能装入浮点尾数。对 INT64_MIN 同样安全。
    if (static_cast<int>(std::bit_width(magnitude)) - std::countr_zero(magnitude) > limits::digits)
      return unexpected{numeric_errc::precision_loss};
  } else if constexpr (std::integral<To>) {
    if (!std::isfinite(source))
      return unexpected{numeric_errc::nonfinite};
    if (std::trunc(source) != source)
      return unexpected{numeric_errc::fractional};
    // 使用可精确表示的开上界，避免把 UINT64_MAX 转成 double 时向上舍入。
    const From upper = std::ldexp(From{1}, limits::digits);
    const From lower = std::signed_integral<To> ? -upper : From{0};
    if (source < lower || source >= upper)
      return unexpected{numeric_errc::out_of_range};
  } else if constexpr (sizeof(To) < sizeof(From)) {
    if (std::isfinite(source)) {
      if (std::fabs(source) > static_cast<From>((limits::max)()))
        return unexpected{numeric_errc::out_of_range};
      if (static_cast<From>(static_cast<To>(source)) != source)
        return unexpected{numeric_errc::precision_loss};
    }
  }
  return static_cast<To>(source);
}
} // namespace detail

/** @brief 将四种数值 kind 精确转换到整数、float 或 double。布尔与字符串返回种类错误。 */
template <typename To>
  requires((std::integral<To> && !std::same_as<To, bool> && sizeof(To) <= sizeof(std::uint64_t)) ||
           std::same_as<To, float> || std::same_as<To, double>) &&
          std::same_as<To, std::remove_cv_t<To>>
[[nodiscard]] result<To, numeric_errc> numeric_cast(const value& input) {
  switch (input.kind()) {
  case value_kind::int64:
    return detail::exact_numeric<To>(*input.get_if<std::int64_t>());
  case value_kind::uint64:
    return detail::exact_numeric<To>(*input.get_if<std::uint64_t>());
  case value_kind::float32:
    return detail::exact_numeric<To>(*input.get_if<float>());
  case value_kind::float64:
    return detail::exact_numeric<To>(*input.get_if<double>());
  default:
    return unexpected{numeric_errc::wrong_kind};
  }
}
} // namespace caors::core

#endif
