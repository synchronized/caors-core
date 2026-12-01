// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_ERROR_H_
#define CAORS_BASE_ERROR_H_

#include "caors/export.h"

#include <system_error>
#include <type_traits>

namespace caors {

/** @brief 通用错误码，供跨模块 API 和 `std::error_code` 适配使用。 */
enum class errc {
  success = 0,
  invalid_argument = 1,
  frozen = 16,
  pending = 17,
  cancelled = 18,
  out_of_memory = 22,
  unsupported = 21,
  backend_failure = 24,
};

/** @brief 获取 CAORS 通用错误分类。 */
[[nodiscard]] CAORS_API const std::error_category& error_category() noexcept;

/** @brief 将 CAORS 通用错误码转换为 `std::error_code`。 */
[[nodiscard]] CAORS_API std::error_code make_error_code(errc code) noexcept;

/**
 * @brief 保留错误分类和值的轻量状态。布尔值为真表示失败，零值统一表示成功。
 *
 * 标准错误分类由提供者拥有，提供者须活过错误对象及从中取得的 std::error_code。
 */
class error {
public:
  constexpr error() noexcept = default;
  /** @brief 创建 Base 通用状态，支持常量求值。 */
  constexpr error(errc value) noexcept : value_(static_cast<int>(value)) {}
  /** @brief 保存标准错误码的值和分类，供多模块入口透传失败原因。 */
  error(std::error_code code) noexcept
      : value_(code.value()), category_(code ? &code.category() : nullptr) {}
  /** @brief 接受已适配 std::error_code 的模块错误枚举。 */
  template <typename E>
    requires std::is_error_code_enum_v<E>
  error(E value) noexcept : error(std::error_code{value}) {}

  [[nodiscard]] static constexpr error ok() noexcept { return {}; }
  /** @brief 取得分类内的数值，仅用于诊断。比较错误原因时应同时比较分类。 */
  [[nodiscard]] constexpr int value() const noexcept { return value_; }
  [[nodiscard]] constexpr bool succeeded() const noexcept { return value_ == 0; }
  [[nodiscard]] constexpr bool failed() const noexcept { return !succeeded(); }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return failed(); }
  /** @brief 转换为保留来源分类的标准错误码。 */
  [[nodiscard]] std::error_code code() const noexcept {
    return {value_, category_ ? *category_ : error_category()};
  }

  friend constexpr bool operator==(error lhs, error rhs) noexcept {
    if (lhs.value_ != rhs.value_)
      return false;
    return lhs.category_ == rhs.category_ || lhs.code() == rhs.code();
  }

private:
  int value_{};
  const std::error_category* category_{};
};

} // namespace caors

namespace caors::base {
using caors::errc;
using caors::error;
using caors::error_category;
using caors::make_error_code;
} // namespace caors::base

namespace std {

template <> struct is_error_code_enum<caors::errc> : true_type {};

} // namespace std

#endif
