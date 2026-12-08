// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/execution_diagnostics.h"
#include "caors/execution/manual_executor.h"

namespace {
struct receiver final : caors::diagnostics::trace_sink {
  bool valid = true;
  unsigned count = 0;
  void write(const caors::diagnostics::trace_event& event) override {
    valid &= event.name == (count++ == 0 ? "update" : "frame") && event.begin <= event.end;
  }
};
} // namespace

int main() {
  receiver sink;
  caors::integration::execution_trace observer{sink, "frame"};
  caors::execution::manual_executor main{1};
  main.set_work_observer(&observer);
  if (!main.try_post(caors::execution::work_item{
          [&]() noexcept { caors::diagnostics::scoped_zone update{&sink, "update"}; }}))
    return 1;
  main.close();
  main.poll();
  return sink.valid && sink.count == 2 ? 0 : 1;
}
