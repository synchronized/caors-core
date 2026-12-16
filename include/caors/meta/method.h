// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/meta/argument.h"
#include "caors/meta/match_kind.h"
#include "caors/meta/detail/call/pack_arguments.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"

#include "caors/meta/invoke_result.h"
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {

namespace detail {
struct method_record;
class overloads_record;
class method_access;
struct base_cast_path;
} // namespace detail

class overloads;

/** @brief 方法重载使用的匹配结果分类。 */
using method_match_kind = match_kind;

/**
 * @brief 成员方法反射只读视图。
 *
 * 每个句柄借用所属注册代的一条具体声明，可查询签名和元数据。成员方法调用需要实例；
 * 参数类型不匹配、实例为空或通过只读实例调用非 const 方法时返回失败结果。
 * 启用异常时，通过方法句柄或重载组调用的原生方法所抛异常原样传播。
 */
class CAORS_API method final {
public:
  method() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] string_name name() const noexcept;
  /** @brief 返回声明此方法的类型。模块函数或无效方法返回空视图。 */
  [[nodiscard]] meta::type get_declaring_type() const noexcept;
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
  /** @brief 匹配位置实参。类型或文本不匹配返回 false，临时分配失败可抛出异常。 */
  [[nodiscard]] bool matches_arguments(std::span<const argument> arguments,
                                       argument_match_options options = {}) const;
  /** @brief 匹配具名实参，临时分配失败与位置实参遵循相同约定。 */
  [[nodiscard]] bool matches_arguments(std::span<const named_argument> arguments,
                                       argument_match_options options = {}) const;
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
    const return_type* value = result.template try_cast<const return_type>();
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
    const return_type* value = result.template try_cast<const return_type>();
    if (value == nullptr) {
      return std::nullopt;
    }

    return *value;
  }

private:
  friend class detail::method_access;

  method(const detail::method_record* reflected_method, meta::type owner,
         const detail::base_cast_path* path) noexcept;
  [[nodiscard]] const detail::method_record* info() const noexcept;

  meta::type owner_{};
  const detail::base_cast_path* path_ = nullptr;
  const detail::method_record* record_ = nullptr;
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

namespace detail {
// 继承得到的重载须保留查找时确定的基类路径。
template <> struct member_projection<method, method_record> {
  type owner{};
  const method_record* first{};
  const base_cast_path* path{};
  CAORS_API method operator()(std::size_t index) const noexcept;
};
} // namespace detail

/** @brief 按登记顺序借用同名方法的具体重载。 */
using overload_range = detail::member_range<method, detail::method_record>;

/**
 * @brief 同名成员方法重载集合只读视图。
 *
 * `meta::overloads` 不拥有方法数据。它表示同一个方法名下的一组具体重载；调用时会根据
 * `argument` 参数匹配唯一重载，匹配失败或存在多个匹配时返回失败结果。
 */
class CAORS_API overloads final {
public:
  /** @brief 按登记顺序投影方法。迭代器独立于组句柄，借用注册代和原生模块。 */
  class iterator {
  public:
    using iterator_concept = std::forward_iterator_tag;
    using iterator_category = std::input_iterator_tag;
    using value_type = method;
    using difference_type = std::ptrdiff_t;
    using reference = method;
    using pointer = void;

    iterator() noexcept = default;
    [[nodiscard]] method operator*() const noexcept { return projection_(index_); }
    iterator& operator++() noexcept {
      ++index_;
      return *this;
    }
    iterator operator++(int) noexcept {
      auto previous = *this;
      ++*this;
      return previous;
    }
    [[nodiscard]] bool operator==(const iterator& other) const noexcept {
      return projection_.first == other.projection_.first && index_ == other.index_;
    }

  private:
    friend class overloads;
    using projection = detail::member_projection<method, detail::method_record>;
    iterator(projection project, std::size_t index) noexcept
        : projection_(project), index_(index) {}
    projection projection_{};
    std::size_t index_{};
  };

  overloads() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] string_name name() const noexcept;
  /** @brief 返回借用所属注册代的重载范围，无效方法组返回空范围。 */
  [[nodiscard]] overload_range methods() const noexcept;
  /** @brief 查询具体重载数量，无效组返回零。 */
  [[nodiscard]] std::size_t size() const noexcept { return methods().size(); }
  [[nodiscard]] bool empty() const noexcept { return size() == 0; }
  /** @brief 按登记顺序访问，越界时返回无效方法。 */
  [[nodiscard]] method at(std::size_t index) const noexcept { return methods().at(index); }
  [[nodiscard]] iterator begin() const noexcept;
  [[nodiscard]] iterator end() const noexcept;
  /** @brief 仅当组中恰有一个重载时返回该方法，否则返回空视图。 */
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

  friend class type;
  friend class declared_members;
  friend class module;
  [[nodiscard]] const registry* context() const noexcept;
  [[nodiscard]] invoke_result invoke_positional(any_ref host, std::span<const argument> args,
                                                argument_match_options options,
                                                bool allow_reference) const;
  [[nodiscard]] invoke_result invoke_positional(const_any_ref host, std::span<const argument> args,
                                                argument_match_options options,
                                                bool allow_reference) const;
  [[nodiscard]] invoke_result invoke_positional(std::span<const argument> args,
                                                argument_match_options options,
                                                bool allow_reference) const;

  overloads(const detail::overloads_record* data, meta::type owner,
            const detail::base_cast_path* path) noexcept;

  meta::type owner_{};
  const detail::base_cast_path* path_ = nullptr;
  const detail::overloads_record* record_ = nullptr;
};

template <cap::access A, typename... Args>
invoke_result type::invoke(std::string_view name, basic_any_ref<A> host, Args&&... args) const {
  const auto group = find_overloads(name);
  const detail::native_arguments<Args...> call{registry_, std::forward<Args>(args)...};
  return group.invoke_positional(host, call.values, {}, call.allow_reference);
}

template <cap::access A, typename... Args>
invoke_result declared_members::invoke(std::string_view name, basic_any_ref<A> host,
                                       Args&&... args) const {
  const auto group = find_overloads(name);
  const detail::native_arguments<Args...> call{owner_.registry_, std::forward<Args>(args)...};
  return group.invoke_positional(host, call.values, {}, call.allow_reference);
}

} // namespace caors::meta
