// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "service.h"
#include <atomic>
#include <caors/execution/executor_ref.h>
#include <thread>
namespace probe {
bool compute(unsigned char*, unsigned) noexcept;
class native {
  struct packet {
    bytes data;
    std::atomic<state> status{state::pending};
  };
  caors::executor_ref pool;
  std::shared_ptr<packet> active;

public:
  explicit native(caors::executor_ref executor) : pool(executor) {}
  bool ready() const { return true; }
  bool unavailable() const { return false; }
  bool start(unsigned, bytes& input) try {
    active = std::make_shared<packet>();
    active->data = std::move(input);
    auto posted =
        pool.try_post(caors::work_item{[p = active, host = std::this_thread::get_id()]() noexcept {
          const bool ok = host != std::this_thread::get_id() &&
                          compute(p->data.data(), static_cast<unsigned>(p->data.size()));
          p->status.store(ok ? state::done : state::failed, std::memory_order_release);
        }});
    if (!posted)
      active.reset();
    return bool(posted);
  } catch (const std::bad_alloc&) {
    active.reset();
    return false;
  }
  state poll(unsigned, bytes& output) {
    const auto status = active->status.load(std::memory_order_acquire);
    if (status != state::pending) {
      output = std::move(active->data);
      active.reset();
    }
    return status;
  }
};
}
