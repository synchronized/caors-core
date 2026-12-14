// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_diagnostics.h"
#include "caors/diagnostics/log_buffer.h"

namespace {
struct receiver final : caors::diagnostics::log_sink {
  unsigned count = 0;
  bool valid = true;
  void write(const caors::diagnostics::log_record& record) override {
    const auto expected =
        count++ == 0 ? "allocate bytes=32 alignment=16" : "deallocate bytes=32 alignment=16";
    valid &= record.category == "memory" && record.text == expected &&
             record.level == caors::diagnostics::log_level::debug;
  }
};
} // namespace

int main() {
  caors::tracking_resource storage;
  caors::diagnostics::log_buffer buffer{2, 128, &storage};
  caors::diagnostics::logger logger;
  caors::debug_tracking_resource tracked;
  const auto allocations = storage.statistics().allocation_count;
  auto round_trip = [&] {
    auto* ptr = tracked.allocate(32, 16);
    tracked.deallocate(ptr, 32, 16);
  };
  caors::integration::set_memory_logger(tracked, &logger);
  logger.set_sink(&buffer, caors::diagnostics::log_level::info);
  round_trip();
  logger.set_sink(&buffer);
  round_trip();
  round_trip();
  caors::integration::set_memory_logger(tracked, nullptr);
  round_trip();
  caors::diagnostics::trace_buffer trace{2};
  auto session = trace.start();
  caors::integration::memory_trace target{trace, session};
  caors::integration::set_memory_trace(tracked, &target);
  round_trip();
  caors::integration::set_memory_trace(tracked, nullptr);
  std::array<caors::diagnostics::captured_event, 2> records{};
  if (!trace.stop(session) || trace.snapshot(session, records) != 2 ||
      records[0].name() != "allocate bytes=32 alignment=16" ||
      records[1].name() != "deallocate bytes=32 alignment=16")
    return 2;
  receiver sink;
  return buffer.drain(sink) == 2 && sink.valid && buffer.dropped() == 2 &&
                 storage.statistics().allocation_count == allocations && !tracked.has_leaks()
             ? 0
             : 1;
}
