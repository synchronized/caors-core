// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "operation.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <new>
#include <optional>
#include <utility>
#include <vector>

namespace probe {
using bytes = std::vector<unsigned char>;
enum class state { pending, done, cancelled, failed, rejected };
struct limits {
  unsigned output;
  unsigned scratch = 0;
};
constexpr unsigned max_input = 16u << 20;
constexpr unsigned max_output = 64u << 20;

// 单宿主接纳与推进，独占结果可以在其他线程释放。额度是逻辑工作集，不等于进程峰值。
struct reservation {
  std::shared_ptr<std::atomic_size_t> used;
  std::size_t amount;
  reservation(std::shared_ptr<std::atomic_size_t> counter, std::size_t n)
      : used(std::move(counter)), amount(n) {
    used->fetch_add(n);
  }
  reservation(const reservation&) = delete;
  void reduce(std::size_t keep) noexcept {
    used->fetch_sub(amount - keep);
    amount = keep;
  }
  ~reservation() { reduce(0); }
};
struct response {
  unsigned ticket{};
  state status{state::pending};
  response() = default;
  response(unsigned id, state value) : ticket(id), status(value) {}
  // 输出和额度一起移动。外部仅借用像素，避免取走存储后提前归还额度。
  std::span<const unsigned char> view() const noexcept {
    return data.storage ? data.view() : std::span<const unsigned char>{};
  }

private:
  template <class> friend class service;
  std::unique_ptr<reservation> charge;
  output data;
};

// 单在途，加一个等待槽。宿主在关闭后仍须推进到 drained，再销毁服务及借用的执行器。
template <class Driver> class service {
  struct slot {
    response value;
    bytes input;
    unsigned limit{};
    bool discard{};
  };
  Driver driver;
  std::array<slot, 2> slots{};
  unsigned first{}, count{}, sequence{};
  bool running{}, closing{};
  std::shared_ptr<std::atomic_size_t> used = std::make_shared<std::atomic_size_t>(0);
  std::size_t budget = 128u << 20;

public:
  template <class... Args> explicit service(Args&&... args) : driver(std::forward<Args>(args)...) {}
  service(const service&) = delete;
  bool ready() { return !closing && driver.ready(); }
  bool unavailable() { return driver.unavailable(); }
  bool drained() const { return count == 0; }
  std::size_t held() const { return used->load(); }
  void set_budget(std::size_t n) { budget = n; }
  unsigned submit(bytes& input) { return submit(input, {static_cast<unsigned>(input.size())}); }
  unsigned submit(bytes& input, limits cap) {
    const auto total = std::uint64_t(input.capacity()) + cap.output + cap.scratch;
    if (!ready() || count == slots.size() || input.empty() || input.capacity() > max_input ||
        !cap.output || cap.output > max_output || sequence == UINT32_MAX || total > budget ||
        held() > budget - total)
      return 0;
    auto& item = slots[(first + count) % slots.size()];
    auto charge = std::unique_ptr<reservation>(
        new (std::nothrow) reservation(used, static_cast<std::size_t>(total)));
    if (!charge)
      return 0;
    item.value = {++sequence, state::pending};
    item.value.charge = std::move(charge);
    item.input = std::move(input);
    item.limit = cap.output;
    item.discard = false;
    ++count;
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
  // 等待真实回执后再释放额度，取消不能让在途工作被新请求覆盖。
  std::optional<response> poll() {
    if (!count)
      return {};
    auto& item = slots[first];
    auto& r = item.value;
    if (!running && !item.discard) {
      running = driver.start(r.ticket, item.input, item.limit);
      if (running)
        return {};
      r.status = state::failed;
    } else if (running) {
      r.status = driver.poll(r.ticket, r.data, item.discard);
      if (r.status == state::pending)
        return {};
      running = false;
    }
    bytes{}.swap(item.input);
    if (item.discard)
      r.status = state::cancelled;
    if (r.status == state::done && !r.data.valid(item.limit))
      r.status = state::failed;
    if (r.status != state::done)
      r.data = {};
    r.charge->reduce(r.data.size);
    first = (first + 1) % slots.size();
    --count;
    return std::move(r);
  }
};
}
