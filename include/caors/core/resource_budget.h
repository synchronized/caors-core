// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <cstddef>
#include <memory>
#include <utility>

namespace caors::core {

/** @brief 固定字节上限的预算。多个线程可同时申请额度和查询用量。 */
class resource_budget final {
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
    friend class resource_budget;
    reservation(std::shared_ptr<state> owner, std::size_t bytes) noexcept
        : state_(std::move(owner)), bytes_(bytes) {}

    std::shared_ptr<state> state_;
    std::size_t bytes_ = 0;
  };

  /** @brief 以字节为单位设置总上限，并在长期堆上创建共享计数状态。 */
  explicit CAORS_API resource_budget(std::size_t limit);
  resource_budget(const resource_budget&) = delete;
  resource_budget& operator=(const resource_budget&) = delete;

  /** @brief 尝试取得指定字节数。额度不足时立即返回空凭证，申请过程不分配内存。 */
  [[nodiscard]] CAORS_API reservation try_reserve(std::size_t bytes) const noexcept;
  /** @brief 返回固定的字节上限。 */
  [[nodiscard]] CAORS_API std::size_t limit() const noexcept;
  /** @brief 返回当前已占用的字节数。并发读取得到瞬时快照。 */
  [[nodiscard]] CAORS_API std::size_t used() const noexcept;

private:
  std::shared_ptr<state> state_;
};

} // namespace caors::core
