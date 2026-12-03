// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/string_name.h"

#include <cstdint>
#include <string_view>
#include <utility>

namespace caors::serialization {

/** @brief 序列化后端能力。 */
enum class format_features : std::uint32_t {
  none = 0,
  named_fields = 1U << 0,
  numeric_fields = 1U << 1,
  ordered_fields = 1U << 2,
  self_describing = 1U << 3,
  schema_required = 1U << 4,
};

[[nodiscard]] constexpr format_features operator|(format_features lhs,
                                                  format_features rhs) noexcept {
  return static_cast<format_features>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr format_features operator&(format_features lhs,
                                                  format_features rhs) noexcept {
  return static_cast<format_features>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr bool has_feature(format_features features,
                                         format_features feature) noexcept {
  return (features & feature) != format_features::none;
}

/** @brief 用户注册时填写的单个字段序列化配置。 */
struct field_options {
  string_name field_name{};
  string_name serialized_name{};
  string_name legacy_serialized_name{};
  std::uint32_t field_id = 0;
  std::uint32_t legacy_field_id = 0;
  std::uint32_t version_added = 0;
  std::uint32_t version_removed = 0;
  bool required = false;
  bool skipped = false;

  [[nodiscard]] constexpr bool valid() const noexcept { return !field_name.empty(); }
};

/**
 * @brief 提交后的字段序列化 schema。
 *
 * `field_schema` 只保存公开字段配置。运行期属性视图、codec 和标量 ops 等调度缓存由序列化
 * 内部按需编译，不暴露在公开 schema 结构中。
 */
struct field_schema : field_options {
  field_schema() = default;
  explicit field_schema(field_options options) noexcept : field_options(std::move(options)) {}
};

/** @brief 创建字段序列化配置。 */
[[nodiscard]] inline field_options make_field(std::string_view field_name,
                                              std::string_view serialized_name = {},
                                              bool skipped = false, std::uint32_t field_id = 0) {
  return field_options{
      string_name{field_name},
      serialized_name.empty() ? string_name{field_name} : string_name{serialized_name},
      {},
      field_id,
      0,
      0,
      0,
      false,
      skipped,
  };
}

} // namespace caors::serialization
