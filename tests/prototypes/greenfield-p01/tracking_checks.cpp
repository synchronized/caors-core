// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/debug_tracking.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory_resource>
#include <string_view>

namespace {
using caors::memory::debug_tracking_resource;
using caors::memory::tracking_resource;

std::size_t raw_calls{}, fail_at{}, metadata{}, peak{};
constexpr std::size_t width = 256, size = 64, alignment = 16;
caors::memory::memory_debug_options unguarded() {
  caors::memory::memory_debug_options result;
  result.guard_size = 0;
  result.fill_on_allocate = false;
  result.fill_on_deallocate = false;
  return result;
}

struct growth_point {
  std::size_t index = 0, calls = 0;
};

growth_point discover_growth() {
  growth_point growth;
  debug_tracking_resource tracker(std::pmr::new_delete_resource(), unguarded());
  std::array<void*, width> blocks{};
  const auto initial = metadata;
  for (std::size_t i = 0; i < width; ++i) {
    raw_calls = 0;
    blocks[i] = tracker.allocate(size, alignment);
    // 首次插入之后，节点之外再次申请存储的插入点会触发表扩容。
    if (i && raw_calls > 1 && !growth.calls)
      growth = {i, raw_calls};
  }
  std::printf("live_blocks=%zu payload=%zu metadata_initial=%zu metadata_live=%zu "
              "metadata_peak=%zu growth_index=%zu growth_calls=%zu\n",
              width, width * size, initial, metadata, peak, growth.index, growth.calls);
  for (auto* block : blocks)
    tracker.deallocate(block, size, alignment);
  return growth;
}

bool check_failure(std::size_t existing, std::size_t ordinal) {
  tracking_resource payload(std::pmr::new_delete_resource());
  debug_tracking_resource tracker(&payload, unguarded());
  std::array<void*, width> blocks{};
  for (std::size_t i = 0; i < existing; ++i)
    blocks[i] = tracker.allocate(size, alignment);
  const auto before = metadata;
  raw_calls = 0;
  fail_at = ordinal;
  auto* failed = tracker.try_allocate_debug(size, alignment);
  fail_at = 0;
  const auto stats = payload.statistics();
  if (failed || raw_calls != ordinal || metadata != before ||
      stats.allocation_count != existing + 1 || stats.deallocation_count != 1 ||
      stats.bytes_in_use != existing * size || tracker.live_allocation_count() != existing ||
      tracker.debug_statistics().memory.allocation_count != existing)
    return false;
  blocks[existing] = tracker.allocate(size, alignment);
  for (std::size_t i = 0; i <= existing; ++i)
    tracker.deallocate(blocks[i], size, alignment);
  return !tracker.has_leaks() && !payload.statistics().bytes_in_use &&
         !tracker.debug_statistics().invalid_deallocation_count;
}

bool check_growth() {
  const auto point = discover_growth();
  if (!point.calls || metadata)
    return false;
  for (std::size_t i = 1; i <= point.calls; ++i)
    if (!check_failure(point.index, i) || metadata)
      return false;

  // 部分标准库在空表构造期间分配哨兵，失败时外层状态存储也必须正确释放。
  raw_calls = 0;
  {
    debug_tracking_resource tracker(std::pmr::new_delete_resource());
  }
  const auto construction_calls = raw_calls;
  for (std::size_t i = 1; i <= construction_calls; ++i) {
    raw_calls = 0;
    fail_at = i;
    bool threw = false;
    try {
      debug_tracking_resource tracker(std::pmr::new_delete_resource());
    } catch (const std::bad_alloc&) {
      threw = true;
    }
    fail_at = 0;
    if (!threw || metadata)
      return false;
  }
  return true;
}

// 上游在申请、释放时重新访问同一张地址表，覆盖正常路径和插入失败的回滚路径。
class inspecting_upstream final : public std::pmr::memory_resource {
public:
  debug_tracking_resource* source = nullptr;
  unsigned calls = 0;
  unsigned records = 0;

private:
  void inspect() {
    ++calls;
    source->for_each_live_allocation([](const auto&, void* p) { ++*static_cast<unsigned*>(p); },
                                     &records);
  }
  void* do_allocate(std::size_t bytes, std::size_t align) override {
    inspect();
    return std::pmr::new_delete_resource()->allocate(bytes, align);
  }
  void do_deallocate(void* block, std::size_t bytes, std::size_t align) override {
    inspect();
    std::pmr::new_delete_resource()->deallocate(block, bytes, align);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

bool check_upstream() {
  inspecting_upstream upstream;
  debug_tracking_resource source(&upstream);
  upstream.source = &source;
  void* first = source.allocate(size, alignment);
  fail_at = raw_calls + 1;
  void* failed = source.try_allocate_debug(size, alignment);
  fail_at = 0;
  source.deallocate(first, size, alignment);
  return !failed && upstream.calls == 4 && upstream.records == 2 && !source.has_leaks();
}

struct observer_context {
  debug_tracking_resource& source;
  debug_tracking_resource& other;
  unsigned calls = 0;
  bool valid = true;
};

void observe(debug_tracking_resource::event_kind kind, std::size_t bytes, std::size_t align,
             void* context) noexcept {
  auto& ctx = *static_cast<observer_context*>(context);
  ++ctx.calls;
  const auto expected = kind == debug_tracking_resource::event_kind::allocated ? 1u : 0u;
  unsigned records = 0;
  ctx.source.for_each_live_allocation([](const auto&, void* p) { ++*static_cast<unsigned*>(p); },
                                      &records);
  ctx.valid &= bytes == size && align == alignment && records == expected &&
               ctx.source.live_allocation_count() == expected;
  for (auto* resource : {&ctx.source, &ctx.other}) {
    auto* block = resource->try_allocate_debug(8, 8);
    if (!block) {
      ctx.valid = false;
      return;
    }
    resource->deallocate(block, 8, 8);
  }
}

bool check_observer() {
  debug_tracking_resource source(std::pmr::new_delete_resource()),
      other(std::pmr::new_delete_resource());
  observer_context ctx{source, other};
  unsigned other_calls = 0;
  source.set_event_observer(observe, &ctx);
  other.set_event_observer([](auto, auto, auto, void* p) noexcept { ++*static_cast<unsigned*>(p); },
                           &other_calls);
  fail_at = raw_calls + 1;
  auto* failed = source.try_allocate_debug(size, alignment);
  fail_at = 0;
  if (failed || ctx.calls)
    return false;
  source.deallocate(source.allocate(size, alignment), size, alignment);
  source.set_event_observer(nullptr);
  source.deallocate(source.allocate(size, alignment), size, alignment);
  other.deallocate(other.allocate(size, alignment), size, alignment);
  std::printf("outer=%u other=%u suppressed_same=%zu suppressed_other=%zu\n", ctx.calls,
              other_calls, source.dropped_events(), other.dropped_events());
  return ctx.valid && ctx.calls == 2 && other_calls == 2 && source.dropped_events() == 4 &&
         other.dropped_events() == 4 && source.debug_statistics().memory.allocation_count == 4 &&
         other.debug_statistics().memory.allocation_count == 3 && !source.has_leaks() &&
         !other.has_leaks();
}
} // namespace

namespace p01 {
bool fail_raw_allocation() noexcept { return ++raw_calls == fail_at; }
void raw_acquired(std::size_t bytes) noexcept {
  metadata += bytes;
  peak = std::max(peak, metadata);
}
void raw_released(std::size_t bytes) noexcept { metadata -= bytes; }
} // namespace p01

int main(int argc, char** argv) {
  if (argc != 2)
    return 2;
  const std::string_view mode = argv[1];
  if (mode == "upstream")
    return check_upstream() && !metadata ? 0 : 1;
  if (mode == "growth")
    return check_growth() ? 0 : 1;
  return mode == "observer" && check_observer() && !metadata ? 0 : 1;
}
