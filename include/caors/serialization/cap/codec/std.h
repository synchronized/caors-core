// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/clock.h"
#include "caors/serialization/cap/codec.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <limits>
#include <utility>

namespace caors::serialization::cap::detail {

/** @brief 按旧存档约定使用原单位计数，系统时间点统一存 Unix epoch 毫秒。 */
template <typename T> struct chrono_count {
  static std::int64_t encode(T value) { return static_cast<std::int64_t>(value.count()); }
  static result<T> decode(std::int64_t count) {
    using rep = typename T::rep;
    if constexpr (std::is_integral_v<rep>) {
      if (!std::in_range<rep>(count))
        return unexpected{error{errc::invalid_argument}};
    } else if (count < std::numeric_limits<rep>::lowest() ||
               count > std::numeric_limits<rep>::max()) {
      return unexpected{error{errc::invalid_argument}};
    }
    return T{static_cast<typename T::rep>(count)};
  }
};

template <> struct chrono_count<caors::system_clock::time_point> {
  using clock = caors::system_clock;
  using unit = std::chrono::milliseconds;
  static std::int64_t encode(clock::time_point value) {
    return std::chrono::duration_cast<unit>(value.time_since_epoch()).count();
  }
  static result<clock::time_point> decode(std::int64_t count) {
    // 先按毫秒检查边界，避免转换回精细时钟单位时乘法溢出。
    constexpr auto first = std::chrono::duration_cast<unit>(clock::duration::min()).count();
    constexpr auto last = std::chrono::duration_cast<unit>(clock::duration::max()).count();
    if (count < first || count > last)
      return unexpected{error{errc::invalid_argument}};
    return clock::time_point{unit{count}};
  }
};

template <typename T>
  requires(std::same_as<T, std::chrono::nanoseconds> ||
           std::same_as<T, std::chrono::microseconds> ||
           std::same_as<T, std::chrono::milliseconds> || std::same_as<T, std::chrono::seconds> ||
           std::same_as<T, std::chrono::minutes> || std::same_as<T, std::chrono::hours> ||
           std::same_as<T, caors::system_clock::time_point>)
struct standard_codec<T> {
  static constexpr bool nullable = false;
  static codec::reference_fields references() { return {}; }
  static data_schema schema() {
    return data_schema::build(std::array<schema_node, 1>{caors::value_kind::int64}).value();
  }
  static error write(writer& out, T value) { return out.write_i64(chrono_count<T>::encode(value)); }
  static result<T> construct(reader_node in) {
    if (auto* count = in.get_if<std::int64_t>())
      return chrono_count<T>::decode(*count);
    return unexpected{error{errc::invalid_argument}};
  }
  static error restore_into(reader_node in, T& target) {
    auto value = construct(in);
    if (!value)
      return value.error();
    target = *value;
    return {};
  }
};

/** @brief 以通用分隔符和 UTF-8 文本保存路径，输入无效时保留原路径。 */
template <> struct CAORS_API standard_codec<std::filesystem::path> {
  static constexpr bool nullable = false;
  static codec::reference_fields references() { return {}; }
  static data_schema schema() {
    return data_schema::build(std::array<schema_node, 1>{caors::value_kind::string}).value();
  }
  static error write(writer& out, const std::filesystem::path& value);
  static result<std::filesystem::path> construct(reader_node in);
  static error restore_into(reader_node in, std::filesystem::path& target);
};
} // namespace caors::serialization::cap::detail
