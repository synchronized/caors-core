// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_diagnostics.h"

#include <cstdio>
#include <limits>

namespace caors::integration {
namespace {
using event_kind = caors::debug_tracking_resource::event_kind;

void log_event(event_kind kind, std::size_t size, std::size_t alignment, void* context) noexcept {
  char text[sizeof("deallocate bytes= alignment=") +
            2 * (std::numeric_limits<std::size_t>::digits10 + 1)];
  static_cast<diagnostics::logger*>(context)->write(diagnostics::log_level::debug, "memory", [&] {
    const char* operation = kind == event_kind::allocated ? "allocate" : "deallocate";
    std::snprintf(text, sizeof(text), "%s bytes=%zu alignment=%zu", operation, size, alignment);
    return std::string_view{text};
  });
}
void trace_event(event_kind kind, std::size_t bytes, std::size_t alignment, void* data) noexcept {
  auto& target = *static_cast<memory_trace*>(data);
  char name[96];
  const int count =
      std::snprintf(name, sizeof(name), "%s bytes=%zu alignment=%zu",
                    kind == event_kind::allocated ? "allocate" : "deallocate", bytes, alignment);
  if (count > 0 && static_cast<std::size_t>(count) < sizeof(name))
    target.buffer.instant(target.session, {name, static_cast<std::size_t>(count)}, target.context);
}
template <std::size_t N>
void save_text(std::array<char, N>& out, const char* input, bool& truncated) noexcept {
  if (!input)
    return;
  std::size_t i = 0;
  for (; i + 1 < N && input[i]; ++i)
    out[i] = input[i];
  if (input[i])
    truncated = true;
}
} // namespace

void set_memory_logger(caors::debug_tracking_resource& resource,
                       diagnostics::logger* logger) noexcept {
  resource.set_event_observer(logger ? log_event : nullptr, logger);
}
void set_memory_trace(debug_tracking_resource& resource, memory_trace* target) noexcept {
  resource.set_event_observer(target ? trace_event : nullptr, target);
}
leak_report capture_leaks(const debug_tracking_resource& resource,
                          std::span<allocation_snapshot> output) noexcept {
  struct collector {
    std::span<allocation_snapshot> slots;
    leak_report result;
  };
  collector state{output, {}};
  resource.for_each_live_allocation(
      [](const memory_debug_record& record, void* data) noexcept {
        auto& [slots, report] = *static_cast<collector*>(data);
        ++report.total;
        if (report.written == slots.size())
          return;
        auto& copy = slots[report.written++];
        copy = {};
        copy.address = reinterpret_cast<std::uintptr_t>(record.ptr);
        copy.size = record.size;
        copy.alignment = record.alignment;
        copy.line = record.line;
        copy.column = record.column;
        save_text(copy.label, record.label, copy.truncated);
        save_text(copy.file, record.file_name, copy.truncated);
        save_text(copy.function, record.function_name, copy.truncated);
        if (copy.truncated)
          ++report.truncated;
      },
      &state);
  return state.result;
}
} // namespace caors::integration
