// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/resource/default_resource.h"

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace caors::core {

template <typename Signature> class unique_function;

/**
 * @brief 独占可调用对象，支持可变调用与只移动捕获。目标异常向上传播，空调用终止进程。
 *
 * 资源和实现目标调用、移动及析构的模块须活过句柄。并发调用由目标自行同步。
 */
template <typename R, typename... Args> class unique_function<R(Args...)> final {
  template <typename F> static consteval bool compatible() {
    if constexpr (!std::is_invocable_r_v<R, F&, Args...>) {
      return false;
    } else if constexpr (std::is_reference_v<R>) {
      // 引用返回必须绑定到实际对象，防止返回值转换产生临时对象。
      using result = std::invoke_result_t<F&, Args...>;
      return std::is_reference_v<result> &&
             std::is_convertible_v<std::add_pointer_t<result>, std::add_pointer_t<R>>;
    }
    return true;
  }

public:
  unique_function() noexcept = default;
  unique_function(const unique_function&) = delete;
  unique_function& operator=(const unique_function&) = delete;
  unique_function(unique_function&&) noexcept = default;
  unique_function& operator=(unique_function&& other) noexcept {
    const auto invoke = other.invoke_;
    storage_ = std::move(other.storage_);
    invoke_ = invoke;
    return *this;
  }

  /** @brief 使用固定默认资源拥有目标；函数指针或成员指针为空时创建空句柄。 */
  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, unique_function>) &&
            (compatible<std::decay_t<F>>()) && std::constructible_from<std::decay_t<F>, F>
  explicit unique_function(F&& callable)
      : unique_function(memory::default_resource(), std::forward<F>(callable)) {}

  /** @brief 借用指定的资源以保存放不进内联空间的目标。 */
  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, unique_function>) &&
            (compatible<std::decay_t<F>>()) && std::constructible_from<std::decay_t<F>, F>
  unique_function(caors::memory::memory_resource& resource, F&& callable) : storage_(resource) {
    using target = std::decay_t<F>;
    if constexpr (std::is_member_pointer_v<target> ||
                  std::is_pointer_v<std::remove_reference_t<F>>) {
      if (static_cast<target>(callable) == nullptr) {
        return;
      }
    }
    bind<target>(std::forward<F>(callable));
  }

  /** @brief 直接构造指定类型的函数对象，支持不可移动目标。 */
  template <typename F, typename... Init>
    requires std::is_class_v<F> && (compatible<F>()) && std::constructible_from<F, Init...>
  unique_function(caors::memory::memory_resource& resource, std::in_place_type_t<F>, Init&&... init)
      : storage_(resource) {
    bind<F>(std::forward<Init>(init)...);
  }

  /** @brief 查询是否持有可调用对象。 */
  [[nodiscard]] explicit operator bool() const noexcept { return storage_.data() != nullptr; }
  /** @brief 返回指定的后备资源；空目标也可查询。 */
  [[nodiscard]] caors::memory::memory_resource& resource() const noexcept {
    return storage_.resource();
  }
  /** @brief 释放目标并保留后备资源。 */
  void reset() noexcept { storage_.reset(); }

  /** @brief 转发实参并调用目标。 */
  R operator()(Args... args) {
    return invoke_target(std::forward<Args>(args)...);
  }

private:
  friend class unique_function<R(Args...) noexcept>;
  R invoke_target(Args&&... args) {
    if (!storage_.data()) {
      CAORS_FATAL("empty unique_function");
    }
    return invoke_(storage_.data(), std::forward<Args>(args)...);
  }

  template <typename F, typename... Init> void bind(Init&&... init) {
    storage_.emplace<F>(std::forward<Init>(init)...);
    invoke_ = [](void* data, Args&&... args) -> R {
      if constexpr (std::is_void_v<R>) {
        (void)std::invoke(*static_cast<F*>(data), std::forward<Args>(args)...);
      } else {
        return std::invoke(*static_cast<F*>(data), std::forward<Args>(args)...);
      }
    };
  }

  erased_storage storage_;
  R (*invoke_)(void*, Args&&...) = nullptr;
};

/** @brief 独占无异常回调，只接受可无异常调用的目标，沿用普通回调的存储与资源策略。 */
template <typename R, typename... Args> class unique_function<R(Args...) noexcept> final {
  using function = unique_function<R(Args...)>;

public:
  unique_function() noexcept = default;
  unique_function(unique_function&&) noexcept = default;
  unique_function& operator=(unique_function&&) noexcept = default;

  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, unique_function>) &&
            std::is_nothrow_invocable_r_v<R, std::decay_t<F>&, Args...> &&
            std::constructible_from<function, F>
  explicit unique_function(F&& callable) : target_(std::forward<F>(callable)) {}

  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, unique_function>) &&
            std::is_nothrow_invocable_r_v<R, std::decay_t<F>&, Args...> &&
            std::constructible_from<function, caors::memory::memory_resource&, F>
  unique_function(caors::memory::memory_resource& resource, F&& callable)
      : target_(resource, std::forward<F>(callable)) {}

  template <typename F, typename... Init>
    requires std::is_nothrow_invocable_r_v<R, F&, Args...> &&
             std::constructible_from<function, caors::memory::memory_resource&,
                                     std::in_place_type_t<F>, Init...>
  unique_function(caors::memory::memory_resource& resource, std::in_place_type_t<F> tag,
                  Init&&... init)
      : target_(resource, tag, std::forward<Init>(init)...) {}

  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(target_); }
  [[nodiscard]] caors::memory::memory_resource& resource() const noexcept {
    return target_.resource();
  }
  void reset() noexcept { target_.reset(); }
  R operator()(Args... args) noexcept { return target_.invoke_target(std::forward<Args>(args)...); }

private:
  function target_;
};

} // namespace caors::core
