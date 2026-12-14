// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

namespace {
// 宿主在自己的事件循环中驱动队列。普通投递和预留续体共用同一份队列寿命。
class host_queue {
public:
  caors::executor_ref executor() noexcept {
    return caors::executor_ref{queue_};
  }
  void tick() { queue_.poll(); }
  void close() { queue_.close(); }

private:
  caors::manual_executor queue_{8, 2};
};
} // namespace

int main() {
  host_queue host;
  int value{};
  auto permit = host.executor().reserve_continuation();
  if (!permit)
    return 1;
  host.close();
  if (!permit->try_post(caors::work_item{[&]() noexcept { value = 42; }}))
    return 1;
  host.tick();
  return value == 42 ? 0 : 1;
}
