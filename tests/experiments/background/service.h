// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "operation.h"
#include <array>
#include <caors/memory/memory_budget.h>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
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
  template <class, class> friend class service;
  caors::memory_budget::reservation charge;
  output data;
};

// 单在途，加一个等待槽。宿主在关闭后仍须推进到 drained，再销毁服务及借用的执行器。
template <class Driver, class Sink = std::monostate> class service {
  struct slot {
    response value;
    caors::memory_budget::reservation work;
    bytes input;
    std::optional<Sink> sink;
    unsigned op{};
    unsigned limit{};
    bool discard{};
  };
  Driver driver;
  std::array<slot, 2> slots{};
  unsigned first{}, count{}, sequence{};
  bool running{}, closing{};
  caors::memory_budget budget{128u << 20};

  // 回收槽位后再通知协程，轮询结果直接交给调用者。
  std::optional<response> finish(slot& item) {
    auto sink = std::move(item.sink);
    auto result = std::move(item.value);
    bytes{}.swap(item.input);
    item.sink.reset();
    item.work = {};
    --count;
    if (result.status != state::done) {
      result.data = {};
      result.charge = {};
    }
    if constexpr (!std::is_same_v<Sink, std::monostate>) {
      if (sink) {
        sink->try_set_value(std::move(result));
        return {};
      }
    }
    return result;
  }

public:
  template <class... Args> explicit service(Args&&... args) : driver(std::forward<Args>(args)...) {}
  service(const service&) = delete;
  bool ready() { return !closing && driver.ready(); }
  bool unavailable() { return driver.unavailable(); }
  bool drained() const { return count == 0; }
  std::size_t held() const { return budget.used(); }
  void set_budget(std::size_t n) { budget.set_limit(n); }
  unsigned submit(bytes& input) { return submit(input, {static_cast<unsigned>(input.size())}); }
  unsigned submit(bytes& input, limits cap, unsigned op = default_op, Sink* sink = nullptr) {
    if (!ready() || !registered(op) || count == slots.size() || input.empty() ||
        input.capacity() > max_input || !cap.output || cap.output > max_output ||
        sequence == UINT32_MAX || cap.scratch > SIZE_MAX - input.capacity())
      return 0;
    auto work = budget.try_reserve(input.capacity() + cap.scratch);
    if (!work)
      return 0;
    auto charge = budget.try_reserve(cap.output);
    if (!charge)
      return 0;
    auto& item = slots[(first + count) % slots.size()];
    item.value = {++sequence, state::pending};
    item.value.charge = std::move(charge);
    item.work = std::move(work);
    item.op = op;
    if (sink)
      item.sink.emplace(std::move(*sink));
    item.input = std::move(input);
    item.limit = cap.output;
    item.discard = false;
    ++count;
    return sequence;
  }
  std::optional<response> cancel(unsigned id) {
    for (unsigned i = 0; i < count; ++i) {
      auto& item = slots[(first + i) % slots.size()];
      if (item.value.ticket != id)
        continue;
      if (!i && running) {
        item.discard = true;
        return {};
      }
      if (!i)
        first = (first + 1) % slots.size();
      item.value.status = state::cancelled;
      return finish(item);
    }
    return {};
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
      running = driver.start(r.ticket, item.op, item.input, item.limit);
      if (running)
        return {};
      r.status = state::failed;
    } else if (running) {
      r.status = driver.poll(r.ticket, r.data, item.discard);
      if (r.status == state::pending)
        return {};
      running = false;
    }
    if (item.discard)
      r.status = state::cancelled;
    if (r.status == state::done && !r.data.valid(item.limit))
      r.status = state::failed;
    first = (first + 1) % slots.size();
    return finish(item);
  }
};
}
