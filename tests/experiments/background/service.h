// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace probe {
using bytes = std::vector<unsigned char>;
enum class state { pending, done, cancelled, failed };
struct response {
  unsigned ticket;
  state status;
  bytes data;
};

// 宿主串行推进。固定两个槽，运行、排队和待领取共用额度。字节操作原地执行。
template <class Driver> class service {
  struct slot {
    response value{};
    bool discard{};
  };
  Driver driver;
  std::array<slot, 2> slots{};
  unsigned first{}, count{}, sequence{};
  bool running{}, closing{};

public:
  template <class... Args> explicit service(Args&&... args) : driver(std::forward<Args>(args)...) {}
  service(const service&) = delete;
  bool ready() { return !closing && driver.ready(); }
  bool unavailable() { return driver.unavailable(); }
  bool drained() const { return count == 0; }

  unsigned submit(bytes& input) {
    if (!ready() || count == slots.size() || input.empty() || input.capacity() > (1u << 20) ||
        sequence == UINT32_MAX)
      return 0;
    slots[(first + count++) % slots.size()] = {{++sequence, state::pending, std::move(input)},
                                               false};
    return sequence;
  }
  void cancel(unsigned id) {
    for (unsigned i = 0; i < count; ++i) {
      auto& item = slots[(first + i) % slots.size()];
      if (item.value.ticket == id)
        item.discard = true;
    }
  }
  void close() {
    closing = true;
    for (auto& item : slots)
      item.discard = true;
  }

  // 取消仅标记丢弃。已派发的写入区必须等后端停止使用后才能回收。
  std::optional<response> poll() {
    if (!count)
      return {};
    auto& item = slots[first];
    auto& r = item.value;
    if (!running && !item.discard) {
      running = driver.start(r.ticket, r.data);
      if (running)
        return {};
      r.status = state::failed;
    } else if (running) {
      r.status = driver.poll(r.ticket, r.data);
      if (r.status == state::pending)
        return {};
      running = false;
    }
    if (item.discard)
      r.status = state::cancelled;
    if (r.status != state::done)
      bytes{}.swap(r.data);
    first = (first + 1) % slots.size();
    --count;
    return std::move(r);
  }
};
}
