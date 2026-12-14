// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/jobs_diagnostics.h"
#include "caors/diagnostics/trace_buffer.h"

int main() {
  using namespace caors;
  auto sink = std::make_shared<diagnostics::trace_buffer>(2);
  const auto session = sink->start();
  auto observer = std::make_shared<integration::job_trace>(sink);
  jobs::job_graph_builder builder;
  auto first = builder.add([](jobs::job_context&) noexcept {});
  auto second = builder.add([](jobs::job_context&) noexcept {});
  if (!builder.precede(first, second))
    return 1;
  auto graph = std::move(builder).build();
  if (!graph)
    return 2;
  auto status = jobs::execute_inline(*graph, {.observer = observer, .measure_waits = true});
  if (!status || *status != jobs::job_status::succeeded)
    return 3;
  auto metrics = observer->snapshot();
  if (metrics.executed.value != 2 || metrics.failed.value)
    return 4;
  std::array<diagnostics::captured_event, 2> events{};
  if (!sink->stop(session) || sink->snapshot(session, events) != 2)
    return 5;
  return events[0].name() == "jobs.node" && events[0].end <= events[1].begin ? 0 : 6;
}
