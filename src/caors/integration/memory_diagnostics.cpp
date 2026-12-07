// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_diagnostics.h"

#include <cstdio>
#include <limits>

namespace caors::integration {
namespace {
using event_kind = memory::debug_tracking_resource::event_kind;

void log_event(event_kind kind, std::size_t size, std::size_t alignment, void* context) noexcept {
  char text[sizeof("deallocate bytes= alignment=") +
            2 * (std::numeric_limits<std::size_t>::digits10 + 1)];
  static_cast<diagnostics::logger*>(context)->write(diagnostics::log_level::debug, "memory", [&] {
    const char* operation = kind == event_kind::allocated ? "allocate" : "deallocate";
    std::snprintf(text, sizeof(text), "%s bytes=%zu alignment=%zu", operation, size, alignment);
    return std::string_view{text};
  });
}
} // namespace

void set_memory_logger(memory::debug_tracking_resource& resource,
                       diagnostics::logger* logger) noexcept {
  resource.set_event_observer(logger ? log_event : nullptr, logger);
}
} // namespace caors::integration
