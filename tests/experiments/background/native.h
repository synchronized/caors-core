// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "service.h"
#include <atomic>
#include <caors/execution/executor_ref.h>
#include <thread>
namespace probe {

class native {
  struct packet {
    bytes data;
    output result;
    std::atomic<state> status{state::pending};
  };
  caors::executor_ref pool;
  std::shared_ptr<packet> active;

public:
  explicit native(caors::executor_ref executor) : pool(executor) {}
  bool ready() const { return true; }
  bool unavailable() const { return false; }
  bool start(unsigned, unsigned op, bytes& input, unsigned limit) try {
    active = std::make_shared<packet>();
    active->data = std::move(input);
    auto posted = pool.try_post(
        caors::work_item{[p = active, op, limit, host = std::this_thread::get_id()]() noexcept {
          if (host != std::this_thread::get_id())
            p->result = compute(op, p->data, limit);
          bytes{}.swap(p->data);
          const bool ok = p->result.valid(limit);
          p->status.store(ok ? state::done : state::failed, std::memory_order_release);
        }});
    if (!posted)
      active.reset();
    return bool(posted);
  } catch (const std::bad_alloc&) {
    active.reset();
    return false;
  }
  state poll(unsigned, output& out, bool) {
    const auto status = active->status.load(std::memory_order_acquire);
    if (status != state::pending) {
      out = std::move(active->result);
      active.reset();
    }
    return status;
  }
};
}
