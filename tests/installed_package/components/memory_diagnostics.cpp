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
  caors::memory::debug_tracking_resource tracked;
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
  receiver sink;
  return buffer.drain(sink) == 2 && sink.valid && buffer.dropped() == 2 &&
                 storage.statistics().allocation_count == allocations && !tracked.has_leaks()
             ? 0
             : 1;
}
