// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/events_execution.h"
#include "caors/events/dispatcher.h"
#include "caors/execution/manual_executor.h"

int main() {
  using namespace caors;
  events::dispatcher events;
  caors::manual_executor game{1};
  caors::work_item retry;
  int total = 0;
  int published = 0;
  auto local = events.sink<int>().connect([&](int) { ++published; });
  auto connection = integration::connect_on(
      events.sink<int>(), caors::executor_ref{game}, [&](int n) noexcept { total += n; },
      [&](caors::submit_error reason, caors::work_item&& work) {
        if (reason == caors::submit_error::full)
          retry = std::move(work);
      });
  events.trigger(3);
  events.trigger(5);
  connection.disconnect();
  events.trigger(7);
  if (!retry || total != 0 || game.poll() != 1 || total != 3 || !game.try_post(std::move(retry)))
    return 1;
  game.close();
  return game.poll() == 1 && total == 8 && published == 3 ? 0 : 1;
}
