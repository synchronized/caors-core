// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/events.h"

int main() {
  caors::dispatcher dispatcher;
  caors::sink<void(const int&)> listeners = dispatcher.sink<int>();
  int total = 0;
  {
    caors::scoped_connection subscription{
        listeners.connect([&](const int& value) { total += value; })};
    dispatcher.enqueue(3);
    dispatcher.update<int>();
  }
  dispatcher.trigger<int>(5);
  return total == 3 && listeners.empty() ? 0 : 1;
}
