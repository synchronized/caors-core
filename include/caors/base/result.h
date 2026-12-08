// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"

#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

namespace caors {

/** @brief 显式构造失败分支，即使 E 与成功值类型相同也可区分。 */
template <typename E> struct unexpected {
  E reason;
};
template <typename E> unexpected(E) -> unexpected<E>;

/**
 * @brief 只保存成功值或错误的其中之一。T 可为 void；T 和 E 均不可为引用。
 * 值和错误由结果拥有，构造及复制移动中的异常按原样传播。
 */
template <typename T, typename E = error> class result {
  static_assert(!std::is_reference_v<T> && std::is_object_v<E>);
  // 枚举错误常按寄存器整块返回，让 void 成功分支也初始化这部分存储。
  struct enum_success {
    constexpr enum_success() noexcept = default;
  private:
    [[maybe_unused]] E reserved{};
  };
  using void_value = std::conditional_t<std::is_enum_v<E>, enum_success, std::monostate>;
  using stored_value = std::conditional_t<std::is_void_v<T>, void_value, T>;
  using storage = std::variant<stored_value, E>;
  static constexpr bool can_switch =
      std::is_nothrow_move_constructible_v<stored_value> || std::is_nothrow_move_constructible_v<E>;

public:
  using value_type = T;
  using error_type = E;

  /** @brief 默认构造成功值；void 的成功分支无载荷。 */
  constexpr result() = default;
  constexpr result(const stored_value& value)
    requires(!std::is_void_v<T> && std::is_copy_constructible_v<T>)
      : data_(std::in_place_index<0>, value) {}
  constexpr result(stored_value&& value)
    requires(!std::is_void_v<T> && std::is_move_constructible_v<T>)
      : data_(std::in_place_index<0>, std::move(value)) {}
  /** @brief 就地构造成功值，允许不可移动的值。 */
  template <typename... Args>
    requires std::is_constructible_v<stored_value, Args...>
  explicit constexpr result(std::in_place_t, Args&&... args)
      : data_(std::in_place_index<0>, std::forward<Args>(args)...) {}
  constexpr result(const unexpected<E>& failure)
    requires std::is_copy_constructible_v<E>
      : data_(std::in_place_index<1>, failure.reason) {}
  constexpr result(unexpected<E>&& failure)
    requires std::is_move_constructible_v<E>
      : data_(std::in_place_index<1>, std::move(failure.reason)) {}

  constexpr result(const result&) = default;
  constexpr result(result&&) = default;
  constexpr result& operator=(const result& other)
    requires(can_switch && std::is_copy_assignable_v<storage>)
  {
    if (this != &other) {
      if (other.has_value())
        assign<0>(std::get<0>(other.data_));
      else
        assign<1>(other.error());
    }
    return *this;
  }
  constexpr result&
  operator=(result&& other) noexcept(std::is_nothrow_move_constructible_v<storage> &&
                                     std::is_nothrow_move_assignable_v<storage>)
    requires(can_switch && std::is_move_constructible_v<stored_value> &&
             std::is_move_assignable_v<stored_value> && std::is_move_constructible_v<E> &&
             std::is_move_assignable_v<E>)
  {
    if (this != &other) {
      if (other.has_value())
        assign<0>(std::get<0>(std::move(other.data_)));
      else
        assign<1>(std::move(other).error());
    }
    return *this;
  }

  [[nodiscard]] constexpr bool has_value() const noexcept { return data_.index() == 0; }
  [[nodiscard]] constexpr bool succeeded() const noexcept { return has_value(); }
  [[nodiscard]] constexpr bool failed() const noexcept { return !has_value(); }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return has_value(); }

  /** @brief 检查成功分支。失败时抛出 std::bad_variant_access，禁用异常的构建终止。 */
  [[nodiscard]] constexpr decltype(auto) value() & { return checked_value(data_); }
  [[nodiscard]] constexpr decltype(auto) value() const& { return checked_value(data_); }
  [[nodiscard]] constexpr decltype(auto) value() && { return checked_value(std::move(data_)); }
  [[nodiscard]] constexpr decltype(auto) value() const&& { return checked_value(std::move(data_)); }

  /** @brief 借用或移出错误；前置条件为 failed()。 */
  [[nodiscard]] constexpr E& error() & noexcept { return *std::get_if<1>(&data_); }
  [[nodiscard]] constexpr const E& error() const& noexcept { return *std::get_if<1>(&data_); }
  [[nodiscard]] constexpr E&& error() && noexcept { return std::move(*std::get_if<1>(&data_)); }
  [[nodiscard]] constexpr const E&& error() const&& noexcept {
    return std::move(*std::get_if<1>(&data_));
  }

  /** @brief 访问成功值；解引用和箭头运算要求 has_value()。 */
  [[nodiscard]] constexpr auto& operator*() & noexcept
    requires(!std::is_void_v<T>)
  {
    return *std::get_if<0>(&data_);
  }
  [[nodiscard]] constexpr const auto& operator*() const& noexcept
    requires(!std::is_void_v<T>)
  {
    return *std::get_if<0>(&data_);
  }
  [[nodiscard]] constexpr auto&& operator*() && noexcept
    requires(!std::is_void_v<T>)
  {
    return std::move(*std::get_if<0>(&data_));
  }
  [[nodiscard]] constexpr const auto&& operator*() const&& noexcept
    requires(!std::is_void_v<T>)
  {
    return std::move(*std::get_if<0>(&data_));
  }
  [[nodiscard]] constexpr T* operator->() noexcept
    requires(!std::is_void_v<T>)
  {
    return std::get_if<0>(&data_);
  }
  [[nodiscard]] constexpr const T* operator->() const noexcept
    requires(!std::is_void_v<T>)
  {
    return std::get_if<0>(&data_);
  }

  /** @brief 成功时返回值，失败时使用备用值。 */
  template <typename U>
  [[nodiscard]] constexpr T value_or(U&& fallback) const&
    requires(!std::is_void_v<T>)
  {
    return has_value() ? **this : static_cast<T>(std::forward<U>(fallback));
  }
  template <typename U>
  [[nodiscard]] constexpr T value_or(U&& fallback) &&
    requires(!std::is_void_v<T>)
  {
    return has_value() ? *std::move(*this) : static_cast<T>(std::forward<U>(fallback));
  }

private:
  template <typename S> static constexpr decltype(auto) checked_value(S&& data) {
    if constexpr (std::is_void_v<T>)
      (void)std::addressof(std::get<0>(data));
    else
      return std::get<0>(std::forward<S>(data));
  }

  template <std::size_t Index, typename U> constexpr void assign(U&& source) {
    using next = std::variant_alternative_t<Index, storage>;
    if (auto* current = std::get_if<Index>(&data_)) {
      *current = std::forward<U>(source);
    } else if constexpr (std::is_nothrow_constructible_v<next, U>) {
      // 整体重建使常量求值也能开始新分支的生命周期；此处分支构造保证不抛。
      std::destroy_at(std::addressof(data_));
      std::construct_at(std::addressof(data_), std::in_place_index<Index>, std::forward<U>(source));
    } else if constexpr (std::is_nothrow_move_constructible_v<next>) {
      next ready(std::forward<U>(source));
      data_.template emplace<Index>(std::move(ready));
    } else {
      // 新分支构造可能抛出时，保存可无异常移回的旧分支，防止结果失去两个分支。
      constexpr auto previous = 1 - Index;
      struct restore {
        storage& target;
        std::variant_alternative_t<previous, storage> saved;
        bool committed = false;
        constexpr ~restore() {
          if (!committed)
            target.template emplace<previous>(std::move(saved));
        }
      } guard{data_, std::get<previous>(std::move(data_))};
      data_.template emplace<Index>(std::forward<U>(source));
      guard.committed = true;
    }
  }
  storage data_;
};

/** @brief 构造一个成功的值结果。 */
template <typename T> [[nodiscard]] constexpr result<std::decay_t<T>> ok(T&& value) {
  return result<std::decay_t<T>>(std::in_place, std::forward<T>(value));
}
/** @brief 构造一个成功的无值结果。 */
[[nodiscard]] inline constexpr result<void> ok() noexcept { return {}; }
/** @brief 按给定错误构造失败结果。 */
template <typename T = void, typename E = error>
[[nodiscard]] constexpr result<T, E> fail(E reason) {
  return unexpected<E>{std::move(reason)};
}

} // namespace caors

namespace caors::base {
using caors::fail;
using caors::ok;
using caors::result;
using caors::unexpected;
}
