// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <cstddef>
#include <memory>
#include <utility>

namespace caors {
namespace detail {
struct budget_request;
}

/** @brief 同一时刻的字节预算读数，记录凭证占用，不代表物理内存用量。 */
struct memory_budget_snapshot {
  std::size_t limit{};     ///< 当前上限。
  std::size_t used{};      ///< 尚未归还的额度。
  std::size_t available{}; ///< 可申请额度，达到或超过上限时为零。
  bool overcommitted{};    ///< 已用额度严格大于上限。
};

/** @brief 可动态调整上限的字节预算。限额变更、申请、归还与快照可并发调用。 */
class memory_budget final {
  friend struct detail::budget_request;
  struct state;

public:
  /** @brief 独占已获准的额度，可移交给其他线程。析构时归还额度，可活过预算对象。 */
  class reservation final {
  public:
    reservation() noexcept = default;
    CAORS_API ~reservation();
    CAORS_API reservation(reservation&& other) noexcept;
    CAORS_API reservation& operator=(reservation&& other) noexcept;

    /** @brief 是否成功取得额度。零字节申请成功时也返回 true。 */
    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(state_); }
    /** @brief 当前凭证持有的字节数。 */
    [[nodiscard]] std::size_t size() const noexcept { return bytes_; }

  private:
    friend class memory_budget;
    friend struct detail::budget_request;
    reservation(std::shared_ptr<state> owner, std::size_t bytes) noexcept
        : state_(std::move(owner)), bytes_(bytes) {}

    std::shared_ptr<state> state_;
    std::size_t bytes_ = 0;
  };

  /** @brief 以字节为单位设置总上限，并在长期堆上创建共享计数状态。 */
  explicit CAORS_API memory_budget(std::size_t limit);
  memory_budget(const memory_budget&) = delete;
  memory_budget& operator=(const memory_budget&) = delete;

  /** @brief 不等待额度释放。正额度不足返回空凭证，零字节始终成功，不分配内存。 */
  [[nodiscard]] CAORS_API reservation try_reserve(std::size_t bytes) const noexcept;
  /** @brief 设置上限。降额不撤销已有凭证，超额期间拒绝新的正额度申请。 */
  CAORS_API void set_limit(std::size_t bytes) noexcept;
  /** @brief 一次读取同一状态下的所有读数。快照不预留额度。 */
  [[nodiscard]] CAORS_API memory_budget_snapshot snapshot() const noexcept;
  /** @brief 返回当前字节上限。与用量一起判断时使用 snapshot()。 */
  [[nodiscard]] CAORS_API std::size_t limit() const noexcept;
  /** @brief 返回当前已占用的字节数。并发读取得到瞬时快照。 */
  [[nodiscard]] CAORS_API std::size_t used() const noexcept;

private:
  std::shared_ptr<state> state_;
};

} // namespace caors
