// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_ERROR_H_
#define CAORS_SERIALIZATION_ERROR_H_

#include "caors/base/error.h"

namespace caors::serialization {

/** @brief 序列化读写与 schema错误。零值表示成功，可转换为 std::error_code。 */
enum class errc {
  success = 0,
  invalid_argument = 1,
  invalid_type = 2,
  invalid_field = 3,
  missing_type = 4,
  not_found = 5,
  already_exists = 6,
  duplicate_name = 8,
  duplicate_field = 11,
  recursion_limit = 20,
  unsupported = 21,
};

/** @brief 返回由同一 Runtime 维护的序列化读写与 schema错误分类。 */
[[nodiscard]] CAORS_API const std::error_category& error_category() noexcept;
/** @brief 保留模块分类，将错误枚举转换为标准错误码。 */
[[nodiscard]] CAORS_API std::error_code make_error_code(errc code) noexcept;

} // namespace caors::serialization

namespace std {
template <> struct is_error_code_enum<caors::serialization::errc> : true_type {};
} // namespace std

#endif
