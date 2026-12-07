// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/events_async.h"
#include "caors/events/dispatcher.h"
#include "caors/execution/manual_executor.h"

namespace {
caors::async::task<int> read_next(caors::events::dispatcher& events) {
  auto event = co_await caors::integration::await_event(events.sink<int>());
  co_return *event;
}
} // namespace

int main() {
  using namespace caors;
  events::dispatcher events;
  execution::manual_executor game{2};
  async::async_runtime runtime;
  auto wait = runtime.root_scope().spawn(read_next(events), execution::executor_ref{game});
  if (!wait || game.poll() != 1 || events.sink<int>().size() != 1)
    return 1;
  game.close();
  events.trigger(42);
  events.trigger(7);
  if (!events.sink<int>().empty() || game.poll() != 1 || !wait->ready())
    return 2;
  return std::move(*wait).get() == 42 && runtime.drained() ? 0 : 3;
}
