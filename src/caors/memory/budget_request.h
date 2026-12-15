// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/memory_budget.h"

namespace caors::detail {
// 请求由调用者持有，入队后保持地址稳定，直到收到唯一一次锁外通知。
struct budget_request {
  enum class status { initial, waiting, granted, cancelled, closed, oversized, full, no_permit };
  memory_budget& owner;
  std::size_t bytes;
  void (*notify)(budget_request&) noexcept;
  bool wait_for_growth{};
  memory_budget::reservation value{};
  status outcome = status::initial;
  budget_request* prev{};
  budget_request* next{};

  bool submit(std::size_t capacity, bool can_suspend) noexcept;
  void cancel() noexcept;
  static void close(memory_budget& budget) noexcept;
  void grant() noexcept;
};
} // namespace caors::detail
