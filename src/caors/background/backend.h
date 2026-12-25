// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/background/service.h"
#include <atomic>

namespace caors::background::detail {
struct work {
  ticket id{};
  compute_fn fn{};
  owned_compute_fn owned_fn{};
  std::uint32_t op{};
  byte_buffer input{};
  output out;
  bool cancelled{};
  std::optional<caors::submit_error> rejected;
  std::optional<compute_error> error;
  std::atomic<bool> returned{};
};

// 只有宿主调用驱动接口。poll 返回 true 后，后台不得再访问请求。
struct driver {
  virtual ~driver() = default;
  virtual void start(module) {}
  virtual service_status status() const noexcept = 0;
  virtual bool valid(const operation&) const noexcept = 0;
  virtual bool account(std::size_t&, std::size_t, std::size_t) const noexcept { return true; }
  virtual std::uint64_t max_sequence() const noexcept { return UINT64_MAX; }
  virtual void dispatch(work&) noexcept = 0;
  virtual bool poll(work&) noexcept = 0;
  virtual void close() noexcept = 0;
};

[[noreturn]] void invalid(const char* message);
std::unique_ptr<driver> make_driver(const native_backend&, module, memory_budget&);
std::unique_ptr<driver> make_driver(const web_backend&, module, memory_budget&);
} // namespace caors::background::detail
