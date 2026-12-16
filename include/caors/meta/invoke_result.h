// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/value/any_ref.h"
#include <utility>
#include <variant>

namespace caors::meta {

/** @brief 反射函数调用结果类型。 */
enum class invoke_result_kind {
  failed,
  void_value,
  value,
  reference,
  const_reference,
};

/** @brief 方法调用失败原因。 */
enum class invoke_failure_reason {
  none,
  invalid_method,
  invalid_object,
  const_violation,
  argument_mismatch,
  ambiguous_overload,
  invocation_failed,
  unsupported_return_value,
};

/**
 * @brief 反射函数调用结果。
 *
 * `invoke_result` 明确区分调用失败、`void` 成功、拥有值返回和引用返回。
 */
class CAORS_API invoke_result final {
public:
  invoke_result() noexcept = default;
  invoke_result(const invoke_result&) = delete;
  invoke_result& operator=(const invoke_result&) = delete;
  invoke_result(invoke_result&&) noexcept = default;
  invoke_result& operator=(invoke_result&&) noexcept = default;

  [[nodiscard]] static invoke_result failed() noexcept { return {}; }
  [[nodiscard]] static invoke_result failed(invoke_failure_reason reason) noexcept {
    invoke_result result{};
    result.failure_reason_ = reason;
    return result;
  }
  [[nodiscard]] static invoke_result void_value() noexcept {
    invoke_result result{};
    result.kind_ = invoke_result_kind::void_value;
    return result;
  }
  [[nodiscard]] static invoke_result value(any value);
  [[nodiscard]] static invoke_result reference(any_ref ref) noexcept;
  [[nodiscard]] static invoke_result reference(const_any_ref ref) noexcept;

  [[nodiscard]] bool succeeded() const noexcept { return kind_ != invoke_result_kind::failed; }
  [[nodiscard]] explicit operator bool() const noexcept { return succeeded(); }
  [[nodiscard]] invoke_result_kind kind() const noexcept { return kind_; }
  [[nodiscard]] invoke_failure_reason failure_reason() const noexcept { return failure_reason_; }
  [[nodiscard]] bool has_value() const noexcept { return kind_ == invoke_result_kind::value; }
  [[nodiscard]] bool has_reference() const noexcept {
    return kind_ == invoke_result_kind::reference || kind_ == invoke_result_kind::const_reference;
  }

  /** @brief 按结果对象的只读性借用拥有值。非值结果返回空的 any。 */
  [[nodiscard]] any& value() noexcept { return value_; }
  [[nodiscard]] const any& value() const noexcept { return value_; }
  /** @brief 取得可写返回引用。只读返回或其他结果产生空引用。 */
  [[nodiscard]] any_ref ref() const noexcept {
    return kind_ == invoke_result_kind::reference ? std::get<any_ref>(ref_) : any_ref{};
  }
  /** @brief 借用可写或只读的原生引用返回值。 */
  [[nodiscard]] const_any_ref const_ref() const noexcept {
    return kind_ == invoke_result_kind::const_reference ? std::get<const_any_ref>(ref_)
                                                        : ref().as_const();
  }

  /** @brief 借用拥有值或引用结果。请求写入只读引用时返回空指针，读取请指定 const T。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] T* try_cast() noexcept {
    if constexpr (std::is_const_v<T>)
      return std::as_const(*this).template try_cast<T>();
    else
      return has_value() ? value_.try_cast<T>() : ref().template try_cast<T>();
  }

  /** @brief 只读结果始终提供只读地址。拥有值的借用随结果移动或销毁而失效。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] const T* try_cast() const noexcept {
    return has_value() ? value_.try_cast<T>() : const_ref().template try_cast<T>();
  }

private:
  invoke_result_kind kind_ = invoke_result_kind::failed;
  invoke_failure_reason failure_reason_ = invoke_failure_reason::none;
  any value_{};
  std::variant<any_ref, const_any_ref> ref_{};
};

} // namespace caors::meta
