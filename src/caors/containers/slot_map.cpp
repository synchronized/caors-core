// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/slot_map.h"

#include "caors/base/assert.h"
#include "caors/base/config.h"

#include <atomic>
#include <stdexcept>

namespace caors::containers::detail {
std::uint64_t next_slot_map_domain() {
  static std::atomic<std::uint64_t> last{0};
  auto value = last.load(std::memory_order_relaxed);
  do {
    if (value == (std::numeric_limits<std::uint64_t>::max)())
      CAORS_FATAL("slot_map 域编号耗尽");
  } while (!last.compare_exchange_weak(value, value + 1, std::memory_order_relaxed));
  return value + 1;
}
void slot_map_index_exhausted() {
#if CAORS_HAS_EXCEPTIONS
  throw std::length_error("slot_map 槽索引耗尽");
#else
  CAORS_FATAL("slot_map 槽索引耗尽");
#endif
}
} // namespace caors::containers::detail
