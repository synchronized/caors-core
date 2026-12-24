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
  service<Driver, caors::completion_source<response>> core;

public:
  template <class... Args>
  explicit async_service(Args&&... args) : core(std::forward<Args>(args)...) {}
  struct request {
    async_service& owner;
    bytes input;
    limits cap;
    unsigned op;
    void bind(caors::completion_source<response> producer) {
      owner.start(input, cap, op, std::move(producer));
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
  request submit(bytes input, limits cap, unsigned op = default_op) {
    return {*this, std::move(input), cap, op};
  }

private:
  void start(bytes& data, limits cap, unsigned op, caors::completion_source<response> producer) {
    auto id = core.submit(data, cap, op, &producer);
    if (!id) {
      producer.try_set_value(response{0, state::rejected});
      return;
    }
  }

public:
  unsigned try_submit(bytes& data, limits cap, unsigned op = default_op) {
    return core.submit(data, cap, op);
  }
  std::optional<response> cancel(unsigned id) { return core.cancel(id); }
  std::optional<response> poll() { return core.poll(); }
  bool ready() { return core.ready(); }
  void close() { core.close(); }
  bool drained() const { return core.drained(); }
  std::size_t held() const { return core.held(); }
};
}
