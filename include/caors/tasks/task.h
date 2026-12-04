// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_TASKS_TASK_H_
#define CAORS_TASKS_TASK_H_

#include "caors/core/unique_function.h"
#include "caors/base/error.h"
#include "caors/memory/resource.h"

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace caors::tasks {

namespace detail {

template <typename Callable>
concept task_callable =
    std::invocable<Callable&> && (std::same_as<std::invoke_result_t<Callable&>, void> ||
                                  std::same_as<std::invoke_result_t<Callable&>, error>);

// 只抛异常的 void callable 会让随后的成功返回不可达，这是合法的任务实现。
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
template <typename F> struct task_target {
  template <typename Source>
  task_target(allocator<F> alloc, Source&& source)
      : callable(std::make_obj_using_allocator<F>(alloc, std::forward<Source>(source))) {}

  error operator()() {
    if constexpr (std::same_as<std::invoke_result_t<F&>, void>) {
      std::invoke(callable);
      return {};
    } else {
      return std::invoke(callable);
    }
  }

  F callable;
};

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

} // namespace detail

/**
 * @brief move-only 任务包装器。
 *
 * Core 可调用对象存储负责内联或按需分配目标，保留 void 和 error 两种返回约定。
 * 提交至 executor 时，目标实现和显式借用的资源须活过任务。
 */
class task final {
public:
  task() noexcept = default;

  template <detail::task_callable Callable>
    requires(!std::same_as<std::remove_cvref_t<Callable>, task>)
  explicit task(Callable&& callable) : task(nullptr, std::forward<Callable>(callable)) {}

  template <detail::task_callable Callable>
    requires(!std::same_as<std::remove_cvref_t<Callable>, task>)
  task(memory_resource* resource, Callable&& callable)
      : callback_(resource ? *resource : base::default_resource(),
                  std::in_place_type<detail::task_target<std::decay_t<Callable>>>,
                  allocator<std::decay_t<Callable>>{resource}, std::forward<Callable>(callable)) {}

  task(const task&) = delete;
  task& operator=(const task&) = delete;

  task(task&&) noexcept = default;
  task& operator=(task&&) noexcept = default;

  /** @brief 查询任务是否持有 callable。 */
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(callback_); }

  /** @brief 查询任务使用的后备资源。空任务返回 nullptr。 */
  [[nodiscard]] memory_resource* resource() const noexcept {
    return callback_ ? &callback_.resource() : nullptr;
  }

  /**
   * @brief 执行任务。
   *
   * 空任务返回 `errc::invalid_argument`。非空任务会调用内部 callable；如果 callable 返回
   * `caors::error`，该错误会原样返回。
   */
  [[nodiscard]] error run() {
    return callback_ ? callback_() : error{caors::errc::invalid_argument};
  }

  /** @brief 等价于 `run()`。 */
  [[nodiscard]] error operator()() { return run(); }

  /** @brief 释放当前 callable，让任务变为空。 */
  void reset() noexcept { callback_.reset(); }

  /** @brief 替换当前 callable，候选构造失败时保留原任务。 */
  template <detail::task_callable Callable>
    requires(!std::same_as<std::remove_cvref_t<Callable>, task>)
  void reset(memory_resource* resource, Callable&& callable) {
    *this = task{resource, std::forward<Callable>(callable)};
  }

  /** @brief 交换两个任务及其资源。 */
  void swap(task& other) noexcept { std::swap(callback_, other.callback_); }

private:
  core::unique_function<error()> callback_;
};

inline void swap(task& lhs, task& rhs) noexcept { lhs.swap(rhs); }

} // namespace caors::tasks

#endif
