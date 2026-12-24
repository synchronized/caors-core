// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "service.h"
#include <caors/async/completion.h>
#include <variant>

namespace probe {
// 独占消费，宿主在同一线程推进 poll 和协程执行器。撤回观察不触碰后端。
using answer = std::variant<caors::submit_error, caors::operation_failure, response>;
template <class Driver> class async_service {
  service<Driver> core;
  std::array<std::optional<caors::completion_source<response>>, 2> producers;

public:
  template <class... Args>
  explicit async_service(Args&&... args) : core(std::forward<Args>(args)...) {}
  struct request {
    async_service& owner;
    bytes input;
    limits cap;
    void bind(caors::completion_source<response> producer) {
      owner.start(input, cap, std::move(producer));
    }
    friend caors::task<answer> caors_as_task(caors::scope& scope, request req) {
      auto pair = caors::make_unique_completion<response>(scope);
      if (!pair)
        co_return pair.error();
      req.bind(std::move(pair->first));
      auto item = co_await std::move(pair->second).observe();
      if (!item)
        co_return item.error();
      co_return std::move(*item);
    }
  };
  request submit(bytes input, limits cap) { return {*this, std::move(input), cap}; }

private:
  void start(bytes& data, limits cap, caors::completion_source<response> producer) {
    auto id = core.submit(data, cap);
    if (!id) {
      producer.try_set_value(response{0, state::rejected});
      return;
    }
    // 连续票号按 FIFO 回收，最多两项；先登记生产端，后续 poll 才会启动。
    producers[id % producers.size()].emplace(std::move(producer));
  }

public:
  void poll() {
    if (auto item = core.poll()) {
      auto& source = producers[item->ticket % producers.size()];
      source->try_set_value(std::move(*item));
      source.reset();
    }
  }
  bool ready() { return core.ready(); }
  void close() { core.close(); }
  bool drained() const { return core.drained(); }
  std::size_t held() const { return core.held(); }
};
}
