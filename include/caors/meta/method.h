// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/member_range.h"

#include "caors/base/export.h"
#include "caors/meta/argument.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace caors::meta {

namespace detail {
class method_record;
class method_set_record;
class method_access;
struct member_path;
} // namespace detail

class method_set;

/** @brief 反射函数调用结果类型。 */
enum class invoke_result_kind {
  failed,
  void_value,
  value,
  reference,
  const_reference,
};

/** @brief 方法匹配结果分类。 */
enum class method_match_kind {
  none,
  exact,
  conversion,
  ambiguous,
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

  [[nodiscard]] const any& value() const noexcept { return value_; }
  [[nodiscard]] any& mutable_value() noexcept { return value_; }
  /** @brief 取得可写返回引用。只读返回或其他结果产生空引用。 */
  [[nodiscard]] any_ref ref() const noexcept {
    return kind_ == invoke_result_kind::reference ? std::get<any_ref>(ref_) : any_ref{};
  }
  /** @brief 借用可写或只读的原生引用返回值。 */
  [[nodiscard]] const_any_ref const_ref() const noexcept {
    return kind_ == invoke_result_kind::const_reference ? std::get<const_any_ref>(ref_)
                                                        : ref().as_const();
  }

  template <typename T>
  [[nodiscard]] const std::remove_cv_t<std::remove_reference_t<T>>* try_get() const noexcept {
    if (has_value()) {
      return value_.try_cast<std::remove_cvref_t<T>>();
    }

    return has_reference() ? const_ref().template try_get<T>() : nullptr;
  }

  template <typename T>
  [[nodiscard]] std::remove_cv_t<std::remove_reference_t<T>>* try_get_mutable() noexcept {
    if (has_value()) {
      return value_.try_cast<std::remove_cvref_t<T>>();
    }

    return ref().template try_get_mutable<T>();
  }

private:
  invoke_result_kind kind_ = invoke_result_kind::failed;
  invoke_failure_reason failure_reason_ = invoke_failure_reason::none;
  any value_{};
  std::variant<any_ref, const_any_ref> ref_{};
};

/**
 * @brief 成员方法反射只读视图。
 *
 * `meta::method` 不拥有方法数据，只引用全局 `meta::registry`
 * 中的内部记录。调用时需要显式传入实例和参数；参数类型不匹配、对象为空或 const 对象调用非
 * const 方法时会返回失败结果。
 */
class CAORS_API method final {
public:
  method() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] string_name name() const noexcept;
  [[nodiscard]] meta::type get_owner_type() const noexcept;
  [[nodiscard]] meta::type get_return_type() const noexcept;
  /** @brief 查询声明的返回形式。无效方法返回 failed，返回 void 的方法返回 void_value。 */
  [[nodiscard]] invoke_result_kind return_kind() const noexcept;
  /** @brief 按声明顺序借用参数的原生类型 ID 和传递方式。无效或无参方法返回空范围。 */
  [[nodiscard]] std::span<const parameter_descriptor> parameters() const noexcept;
  [[nodiscard]] std::size_t parameter_count() const noexcept;
  [[nodiscard]] std::optional<meta::type> get_parameter_type(std::size_t index) const noexcept;
  [[nodiscard]] string_name get_parameter_name(std::size_t index) const noexcept;
  [[nodiscard]] bool const_method() const noexcept;
  /** @brief 查询当前注册目标拥有的元数据。无效视图返回空集合，结果借用所属注册代。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  [[nodiscard]] bool matches_arguments(std::span<const argument> arguments,
                                       argument_match_options options = {}) const noexcept;
  [[nodiscard]] bool matches_arguments(std::span<const named_argument> arguments,
                                       argument_match_options options = {}) const noexcept;
  [[nodiscard]] std::size_t default_argument_count() const noexcept;

  /** @brief 在实例上调用成员方法，保留 void / 值 / 引用返回语义。 */
  [[nodiscard]] invoke_result invoke(any_ref object, std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(const_any_ref object, std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(any_ref object, std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(const_any_ref object,
                                     std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;

  /** @brief 调用全局函数，保留 void / 值 / 引用返回语义。 */
  [[nodiscard]] invoke_result invoke(std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;

  /** @brief 按指定类型调用方法并读取返回值。 */
  template <typename Return, cap::access A>
  [[nodiscard]] std::optional<std::remove_cv_t<std::remove_reference_t<Return>>>
  try_invoke(const basic_any_ref<A>& object, std::span<const argument> arguments = {}) const {
    using return_type = std::remove_cv_t<std::remove_reference_t<Return>>;
    static_assert(std::is_copy_constructible_v<return_type>,
                  "Reflected method return values must be copy constructible");

    invoke_result result = invoke(object, arguments);
    const return_type* value = result.template try_get<return_type>();
    if (value == nullptr) {
      return std::nullopt;
    }

    return *value;
  }

  /** @brief 按指定类型调用全局函数并读取返回值。 */
  template <typename Return>
  [[nodiscard]] std::optional<std::remove_cv_t<std::remove_reference_t<Return>>>
  try_invoke(std::span<const argument> arguments = {}) const {
    using return_type = std::remove_cv_t<std::remove_reference_t<Return>>;
    static_assert(std::is_copy_constructible_v<return_type>,
                  "Reflected method return values must be copy constructible");

    invoke_result result = invoke(arguments);
    const return_type* value = result.template try_get<return_type>();
    if (value == nullptr) {
      return std::nullopt;
    }

    return *value;
  }

private:
  friend class detail::method_access;

  method(const detail::method_record* reflected_method, meta::type owner,
         const detail::member_path* path) noexcept;
  [[nodiscard]] const detail::method_record* info() const noexcept;

  meta::type owner_{};
  const detail::member_path* path_ = nullptr;
  const detail::method_record* method_ = nullptr;
};

/** @brief 同名方法重载集合的结构化匹配结果。 */
class method_match_result final {
public:
  method_match_result() noexcept = default;

  [[nodiscard]] static method_match_result none() noexcept { return {}; }
  [[nodiscard]] static method_match_result ambiguous() noexcept {
    method_match_result result{};
    result.kind_ = method_match_kind::ambiguous;
    return result;
  }
  [[nodiscard]] static method_match_result matched(method value, method_match_kind kind) noexcept {
    method_match_result result{};
    result.kind_ = kind;
    result.method_ = value;
    return result;
  }

  [[nodiscard]] method_match_kind kind() const noexcept { return kind_; }
  [[nodiscard]] bool matched() const noexcept {
    return kind_ == method_match_kind::exact || kind_ == method_match_kind::conversion;
  }
  [[nodiscard]] bool is_ambiguous() const noexcept { return kind_ == method_match_kind::ambiguous; }
  [[nodiscard]] explicit operator bool() const noexcept { return matched(); }
  [[nodiscard]] method value() const noexcept { return method_; }

private:
  method_match_kind kind_ = method_match_kind::none;
  method method_{};
};

/**
 * @brief 同名成员方法重载集合只读视图。
 *
 * `meta::method_set` 不拥有方法数据。它表示同一个方法名下的一组具体重载；调用时会根据
 * `argument` 参数匹配唯一重载，匹配失败或存在多个匹配时返回失败结果。
 */
class CAORS_API method_set final {
public:
  method_set() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] string_name name() const noexcept;
  [[nodiscard]] std::size_t overload_count() const noexcept;
  [[nodiscard]] method overload_at(std::size_t index) const;
  [[nodiscard]] method single() const;
  [[nodiscard]] method_match_result match(std::span<const argument> arguments = {},
                                          argument_match_options options = {}) const;
  [[nodiscard]] method_match_result match(std::span<const named_argument> arguments,
                                          argument_match_options options = {}) const;
  [[nodiscard]] method resolve(std::span<const argument> arguments = {},
                               argument_match_options options = {}) const;
  [[nodiscard]] method resolve(std::span<const named_argument> arguments,
                               argument_match_options options = {}) const;

  /** @brief 在实例上调用唯一匹配的成员方法重载，保留 void / 值 / 引用返回语义。 */
  [[nodiscard]] invoke_result invoke(any_ref object, std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(const_any_ref object, std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(any_ref object, std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(const_any_ref object,
                                     std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;

  /** @brief 调用唯一匹配的全局函数重载，保留 void / 值 / 引用返回语义。 */
  [[nodiscard]] invoke_result invoke(std::span<const argument> arguments = {},
                                     argument_match_options options = {}) const;
  [[nodiscard]] invoke_result invoke(std::span<const named_argument> arguments,
                                     argument_match_options options = {}) const;

private:
  friend class detail::method_access;

  method_set(const detail::method_set_record* reflected_method_set, meta::type owner,
             const detail::member_path* path) noexcept;
  [[nodiscard]] const detail::method_set_record* info() const noexcept;

  meta::type owner_{};
  const detail::member_path* path_ = nullptr;
  const detail::method_set_record* method_set_ = nullptr;
};

} // namespace caors::meta
