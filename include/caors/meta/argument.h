// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_ARGUMENT_H_
#define CAORS_META_ARGUMENT_H_

#include "caors/base/string_name.h"
#include "caors/memory/resource.h"
#include "caors/meta/value/any_ref.h"

#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {

/** @brief 原生方法与构造器签名中的参数传递方式。 */
enum class parameter_mode { value, const_reference, rvalue_reference, mutable_reference };

/** @brief 原生参数的类型身份和传递方式。 */
struct parameter_descriptor {
  type_id native;
  parameter_mode mode;
  friend bool operator==(const parameter_descriptor&, const parameter_descriptor&) = default;
};

namespace detail {
template <typename A> constexpr parameter_mode parameter_mode_of() {
  if constexpr (std::is_lvalue_reference_v<A>)
    return std::is_const_v<std::remove_reference_t<A>> ? parameter_mode::const_reference
                                                       : parameter_mode::mutable_reference;
  else if constexpr (std::is_rvalue_reference_v<A>)
    return parameter_mode::rvalue_reference;
  else
    return parameter_mode::value;
}
} // namespace detail

/** @brief 反射方法参数类型转换策略。默认只允许精确类型匹配。 */
enum class argument_conversion_policy {
  exact_only,
  numeric_safe,
  string_parse,
};

/** @brief 反射方法参数匹配选项。默认保持精确匹配。 */
struct argument_match_options {
  /** @brief 允许调用时省略已注册默认值的尾部参数。 */
  bool allow_default_arguments = false;
  /** @brief 允许调用时按已注册参数名匹配并重排参数。 */
  bool allow_named_arguments = false;
  /** @brief 参数类型转换策略。默认只允许精确类型匹配。 */
  argument_conversion_policy conversion_policy = argument_conversion_policy::exact_only;
  /** @brief 允许查询来源类型注册的自定义参数转换能力。 */
  bool allow_custom_conversions = false;
  /** @brief 方法匹配和调用期间使用的临时资源；为空时使用当前线程临时资源。 */
  memory::memory_resource* scratch_resource = nullptr;
};

/** @brief 借用一次原生调用的实参。源对象须存活至调用结束。 */
class argument final {
public:
  argument() noexcept = default;
  /** @brief 从已有运行期引用创建左值参数。 */
  [[nodiscard]] static argument from(any_ref value) noexcept {
    argument result{};
    result.ref_ = value;
    return result;
  }

  [[nodiscard]] static argument from(const_any_ref value) noexcept {
    return from(detail::any_ref_access::read_only(value));
  }

  [[nodiscard]] static argument ref(const_any_ref value) noexcept { return from(value); }
  [[nodiscard]] static argument ref(any_ref value) noexcept { return from(value); }

  static argument ref(any& value) noexcept { return from(value.borrow()); }
  static argument ref(const any& value) noexcept { return from(value.borrow()); }
  static argument ref(const any&&) = delete;
  static argument cref(const any& value) noexcept { return from(value.borrow()); }
  static argument cref(const any&&) = delete;

  /** @brief 从可写 C++ 对象创建左值参数。 */
  template <typename T> [[nodiscard]] static argument ref(T& value) {
    return from(any_ref::from(value));
  }

  /** @brief 从只读 C++ 对象创建 const 左值参数。 */
  template <typename T> [[nodiscard]] static argument cref(const T& value) {
    return from(any_ref::from_const(value));
  }

  [[nodiscard]] static argument cref(const_any_ref value) noexcept { return from(value); }
  [[nodiscard]] static argument cref(any_ref value) noexcept { return from(value.as_const()); }
  template <typename T> static argument cref(const T&&) = delete;

  /** @brief 借用可移动的左值，允许原生调用从该对象移动。 */
  [[nodiscard]] static argument move(any_ref value) noexcept {
    if (!value.writable())
      return {};
    auto result = from(value);
    result.rvalue_ = true;
    return result;
  }

  [[nodiscard]] bool valid() const noexcept { return ref_.valid(); }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return ref_.get_type(); }
  [[nodiscard]] bool writable() const noexcept { return ref_.writable(); }
  [[nodiscard]] bool rvalue() const noexcept { return rvalue_; }

  template <typename T> [[nodiscard]] bool matches_type() const noexcept {
    return valid() && ref_.template matches_type<T>();
  }

  template <typename T>
  [[nodiscard]] const std::remove_cv_t<std::remove_reference_t<T>>* try_get() const noexcept {
    return valid() ? ref_.template try_get<T>() : nullptr;
  }

  template <typename T>
  [[nodiscard]] std::remove_cv_t<std::remove_reference_t<T>>* try_get_mutable() const noexcept {
    return valid() ? ref_.template try_get_mutable<T>() : nullptr;
  }


private:
  any_ref ref_{};
  bool rvalue_ = false;
};

/**
 * @brief 反射方法参数自定义转换函数表。
 *
 * 该能力挂在来源类型上。方法参数匹配开启 `allow_custom_conversions` 后，会先按目标参数类型查询
 * 来源类型的转换能力；转换结果必须能精确匹配目标参数类型。
 */
struct argument_conversion_ops {
  using can_convert_fn = bool (*)(meta::type target) noexcept;
  using convert_fn = any (*)(const argument& source, meta::type target);

  can_convert_fn can_convert = nullptr;
  convert_fn convert = nullptr;

  [[nodiscard]] bool valid() const noexcept { return can_convert != nullptr && convert != nullptr; }
};

/** @brief 带名称的反射方法调用参数。 */
struct named_argument {
  string_name name{};
  argument value{};

  [[nodiscard]] bool valid() const noexcept { return !name.empty() && value.valid(); }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
};

/** @brief 从已有运行期引用创建左值参数。 */
[[nodiscard]] inline argument arg(any_ref value) noexcept { return argument::from(value); }
[[nodiscard]] inline argument arg(const_any_ref value) noexcept { return argument::from(value); }

[[nodiscard]] inline argument arg(any& value) noexcept { return arg(value.borrow()); }
[[nodiscard]] inline argument arg(const any& value) noexcept { return arg(value.borrow()); }
argument arg(const any&&) = delete;

/** @brief 从可写 C++ 对象创建左值参数。 */
template <typename T> [[nodiscard]] argument arg(T& value) { return argument::ref(value); }

/** @brief 从只读 C++ 对象创建 const 左值参数。 */
template <typename T> [[nodiscard]] argument carg(const T& value) { return argument::cref(value); }
template <typename T> argument carg(const T&&) = delete;

/** @brief 借用拥有者内的对象作为右值实参。 */
[[nodiscard]] inline argument move_arg(any& value) noexcept {
  return argument::move(value.borrow());
}
/** @brief 借用原生可写左值作为右值实参。 */
template <typename T>
  requires(!std::is_const_v<T>)
[[nodiscard]] argument move_arg(T& value) {
  return argument::move(any_ref::from(value));
}

/** @brief 从已有运行期引用创建命名左值参数。 */
[[nodiscard]] inline named_argument narg(std::string_view name, any_ref value) noexcept {
  return named_argument{string_name{name}, argument::from(value)};
}

[[nodiscard]] inline named_argument narg(std::string_view name, const_any_ref value) noexcept {
  return named_argument{string_name{name}, argument::from(value)};
}

/** @brief 从可写 C++ 对象创建命名左值参数。 */
template <typename T> [[nodiscard]] named_argument narg(std::string_view name, T& value) {
  return named_argument{string_name{name}, argument::ref(value)};
}

/** @brief 从只读 C++ 对象创建命名 const 左值参数。 */
template <typename T> [[nodiscard]] named_argument cnarg(std::string_view name, const T& value) {
  return named_argument{string_name{name}, argument::cref(value)};
}
template <typename T> named_argument cnarg(std::string_view, const T&&) = delete;

/** @brief 借用原生对象或 Any 的内容作为命名右值实参。 */
template <typename T>
  requires(!std::is_const_v<T>)
[[nodiscard]] named_argument move_narg(std::string_view name, T& value) {
  return {string_name{name}, move_arg(value)};
}

} // namespace caors::meta

namespace caors {

using meta::arg;
using meta::argument;
using meta::carg;
using meta::cnarg;
using meta::move_arg;
using meta::move_narg;
using meta::named_argument;
using meta::narg;

} // namespace caors

#endif
