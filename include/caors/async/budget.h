// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"
#include "caors/memory/memory_budget.h"

namespace caors {

/** @brief 超出当前上限时的处理方式，排队期间也适用。 */
enum class budget_limit_policy {
  reject,         ///< 超限立即拒绝。
  wait_for_growth ///< 等待增额并保留 FIFO 位置，可能长期阻塞后续请求。
};

/** @brief 固定额度申请失败原因。取消只撤回尚未授予的请求。 */
enum class budget_wait_error {
  cancelled, ///< 收到任务停止请求。
  closed,    ///< 等待队列已关闭。
  oversized, ///< 请求超过当前上限，包括等待期间降额。
  full,      ///< 等待名额已满。
  no_permit  ///< 无法预留执行器续体。
};

/** @brief 唯一交付的额度凭证或申请失败原因。 */
using budget_result = result<memory_budget::reservation, budget_wait_error>;

/** @brief 独立字节预算及其有界 FIFO。成员可并发调用，析构前须结束对队列对象的访问。 */
class budget_queue final {
public:
  /** @brief waiter_capacity 仅限制挂起请求数，零表示仅接受立即可满足的请求。 */
  CAORS_API budget_queue(std::size_t limit, std::size_t waiter_capacity);
  budget_queue(const budget_queue&) = delete;
  budget_queue& operator=(const budget_queue&) = delete;
  /** @brief 自动关闭。已创建的任务和已授予的凭证可活过队列。 */
  CAORS_API ~budget_queue();

  /** @brief 返回共享计数的同步预算，引用有效至队列析构。直接申请可绕过 FIFO。 */
  memory_budget& budget() noexcept { return *budget_; }
  /** @brief 任务开始时申请。严格按入队顺序授予，挂起期间不占用工作线程。 */
  [[nodiscard]] CAORS_API task<budget_result> acquire(std::size_t bytes) const;
  /** @brief 显式选择超限策略。等待增额也占用队列容量，宿主须能独立增额、取消或关闭。 */
  [[nodiscard]] CAORS_API task<budget_result> acquire(std::size_t bytes,
                                                      budget_limit_policy policy) const;
  /** @brief 拒绝后续异步申请并结束等待，不影响同步预算和已授予凭证。 */
  CAORS_API void close() noexcept;

private:
  std::shared_ptr<memory_budget> budget_;
  std::size_t capacity_;
};

} // namespace caors
