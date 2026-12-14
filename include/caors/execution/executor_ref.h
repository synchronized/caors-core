// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/core/unique_function.h"

#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::execution {

/** @brief 独占的无异常工作项。提交失败时调用方仍持有目标。 */
using work_item = caors::unique_function<void() noexcept>;

/** @brief 提交或预留失败的原因。 */
enum class submit_error { invalid, full, closed, out_of_memory };

/** @brief 续体席位策略。默认按需增长；传入整数可设定固定容量（包括零）。 */
struct continuation_slots {
  std::size_t initial_capacity{}; ///< 构造时准备的席位数。
  bool allow_growth = true;       ///< 预留时可按块补充席位，归还的席位可复用。

  constexpr continuation_slots() noexcept = default;
  constexpr continuation_slots(std::size_t fixed_capacity) noexcept
      : initial_capacity(fixed_capacity), allow_growth(false) {}

  /** @brief 预分配 initial 个席位，用尽时继续增长。 */
  static constexpr continuation_slots growing(std::size_t initial) noexcept {
    continuation_slots slots;
    slots.initial_capacity = initial;
    return slots;
  }
};

/** @brief 接受新工作、仅排空已接纳工作、全部结束。 */
enum class executor_state { accepting, draining, stopped };

namespace detail {
class bounded_queue;
}

/** @brief 单次续体许可。执行器须活过许可；放弃许可会归还席位。 */
class continuation_permit final {
public:
  continuation_permit() noexcept = default;
  continuation_permit(continuation_permit&& other) noexcept
      : token_(std::exchange(other.token_, nullptr)), finish_(other.finish_) {}
  continuation_permit& operator=(continuation_permit&& other) noexcept {
    if (this != &other) {
      reset();
      token_ = std::exchange(other.token_, nullptr);
      finish_ = other.finish_;
    }
    return *this;
  }
  ~continuation_permit() { reset(); }

  /** @brief 接管第三方执行器已独占预留的席位，不分配内存。
   *  调用方保证 reservation 地址稳定，不重复交付，适配代码和分配资源活到兑现或放弃。
   *  post 在关闭后也须无条件接管有效任务并排队，release 归还未使用的席位。 */
  template <class Reservation>
    requires requires(Reservation& slot, work_item&& item) {
      { slot.post(std::move(item)) } noexcept -> std::same_as<void>;
      { slot.release() } noexcept -> std::same_as<void>;
    }
  [[nodiscard]] static continuation_permit adopt(Reservation& reservation) noexcept {
    return continuation_permit{std::addressof(reservation),
                               [](void* address, work_item* item) noexcept {
                                 auto& slot = *static_cast<Reservation*>(address);
                                 if (item)
                                   slot.post(std::move(*item));
                                 else
                                   slot.release();
                               }};
  }

  /** @brief 投递一个续体并消费许可；空任务或空许可返回 invalid，保留原有资源。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept {
    if (!token_ || !item)
      return unexpected{submit_error::invalid};
    finish_(std::exchange(token_, nullptr), &item);
    return {};
  }

  /** @brief 主动放弃仍持有的席位。 */
  void reset() noexcept {
    if (token_)
      finish_(std::exchange(token_, nullptr), nullptr);
  }

private:
  friend class detail::bounded_queue;
  using finish_fn = void (*)(void*, work_item*) noexcept;
  continuation_permit(void* token, finish_fn finish) noexcept : token_(token), finish_(finish) {}
  void* token_{};
  finish_fn finish_{};
};

/** @brief 借用执行器的投递入口，可跨线程传递。宿主须保活执行器及适配代码。 */
class executor_ref final {
public:
  template <class E>
    requires(!std::same_as<std::remove_cvref_t<E>, executor_ref> && !std::is_const_v<E>) &&
                requires(E& e, work_item&& w) {
                  { e.try_post(std::move(w)) } noexcept -> std::same_as<result<void, submit_error>>;
                  {
                    e.reserve_continuation()
                  } noexcept -> std::same_as<result<continuation_permit, submit_error>>;
                }
  explicit executor_ref(E& executor) noexcept
      : object_(std::addressof(executor)), ops_(&operations_for<E>()) {}

  /** @brief 成功时接管任务并排队。失败时任务仍可重试。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) const noexcept {
    return ops_->post(object_, std::move(item));
  }
  /** @brief 在启动需要恢复的操作前预留一次续体投递。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() const noexcept {
    return ops_->reserve(object_);
  }

private:
  struct operations {
    result<void, submit_error> (*post)(void*, work_item&&) noexcept;
    result<continuation_permit, submit_error> (*reserve)(void*) noexcept;
  };
  template <class E> static const operations& operations_for() noexcept {
    static constexpr operations table{
        [](void* object, work_item&& item) noexcept {
          return static_cast<E*>(object)->try_post(std::move(item));
        },
        [](void* object) noexcept { return static_cast<E*>(object)->reserve_continuation(); }};
    return table;
  }
  void* object_;
  const operations* ops_;
};

} // namespace caors::execution
