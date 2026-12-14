// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/memory/allocator.h"
#include "caors/memory/arena_resource.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/heap.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/memory_budget.h"
#include "caors/memory/memory_resource.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/resource.h"

#include <algorithm>
#include <limits>
#include <string>
#include <type_traits>

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Memory 向调用方传播了 GLM 设置"
#endif

int main() {
  using namespace caors;
  static_assert(std::is_same_v<decltype(memory_tag_statistics::allocation_count), std::uint64_t>);
  static_assert(std::is_same_v<decltype(memory_tag_statistics::deallocation_count), std::uint64_t>);
  const auto original = memory_tag_table_statistics().limits;
  if (set_memory_tag_limits({0, 20}))
    return 10;
  const auto no_slot = try_register_memory_tag("caors.string_name.x");
  const auto fixed = try_register_memory_tag("caors.string_name");
  if (no_slot || no_slot.error() != std::errc::no_buffer_space || !fixed ||
      set_memory_tag_limits({0, 0}) ||
      try_register_memory_tag("caors.string_name").value() != *fixed)
    return 11;
  if (set_memory_tag_limits({std::numeric_limits<std::uint32_t>::max(), 0}) !=
          std::errc::invalid_argument ||
      set_memory_tag_limits(original))
    return 12;
  if (!memory_tag_name({}).empty() || memory_tag_name(*fixed) != "caors.string_name" ||
      memory_tag_name(register_memory_tag("caors.type_identity")) != "caors.type_identity")
    return 15;
  const auto tag = register_memory_tag("consumer");
  auto& internal = resource(*fixed);
  auto& custom = resource(tag);
  if (internal != custom || custom != internal || default_resource() != internal ||
      internal != default_resource())
    return 13;
  const auto before = statistics(*fixed);
  custom.deallocate(internal.allocate(16, 8), 16, 8);
  if (statistics(*fixed).live_bytes != before.live_bytes ||
      statistics(*fixed).deallocation_count != before.deallocation_count + 1)
    return 14;
  const auto initial = memory_tag_table_statistics();
  constexpr std::string_view boundary_name = "consumer.quota.limit";
  const auto max_bytes = std::max(initial.longest_name_bytes, boundary_name.size());
  if (set_memory_tag_limits({static_cast<std::uint32_t>(initial.entries + 1), max_bytes}))
    return 2;
  const auto at_limit = try_register_memory_tag(boundary_name);
  if (!at_limit || try_register_memory_tag({}).value() != memory_tag{} ||
      try_register_memory_tag("consumer").value() != tag)
    return 3;
  const auto too_many = try_register_memory_tag("next");
  const auto too_long = try_register_memory_tag(std::string(max_bytes + 1, 'x'));
  if (too_many || too_many.error() != std::errc::no_buffer_space || too_long ||
      too_long.error() != std::errc::value_too_large)
    return 4;
  if (set_memory_tag_limits({0, max_bytes}) != std::errc::invalid_argument ||
      set_memory_tag_limits({initial.limits.max_entries, 0}) != std::errc::invalid_argument)
    return 5;
  const auto full = memory_tag_table_statistics();
  if (full.entries != initial.entries + 1 || full.longest_name_bytes != max_bytes ||
      full.limits.max_entries != full.entries || full.limits.max_name_bytes != max_bytes)
    return 6;
#if CAORS_HAS_EXCEPTIONS
  try {
    (void)register_memory_tag("next");
    return 7;
  } catch (const std::system_error& failure) {
    if (failure.code() != std::errc::no_buffer_space)
      return 8;
  }
#endif
  if (set_memory_tag_limits(initial.limits) ||
      register_memory_tag("next").value() != at_limit->value() + 1)
    return 9;
  using namespace std::string_view_literals;
  constexpr auto label = "game.streaming.scene\0mesh"sv;
  const auto from_copy = register_memory_tag(std::string{label});
  const auto borrowed_name = memory_tag_name(from_copy);
  for (unsigned i = 0; i < 32; ++i)
    (void)register_memory_tag("game.lookup." + std::to_string(i));
  if (borrowed_name != label ||
      memory_tag_name(register_memory_tag(label)).data() != borrowed_name.data())
    return 16;
  caors::allocator<int> alloc{caors::resource(tag)};
  auto* ints = alloc.allocate(2);
  auto* raw = caors::heap_allocate(32, 32, tag);
  const auto live = caors::statistics(tag).live_bytes;
  caors::heap_deallocate(raw);
  alloc.deallocate(ints, 2);
  if (live != 32 + 2 * sizeof(int) || caors::statistics(tag).live_bytes != 0)
    return 1;
  caors::arena_resource arena{64};
  {
    caors::arena_scope scope{arena};
    (void)scope.resource()->allocate(8, 8);
  }
  if (arena.statistics().bytes_in_use != 0)
    return 1;
  caors::memory_budget budget{8};
  {
    const auto reservation = budget.try_reserve(8);
    if (!reservation || budget.try_reserve(1))
      return 1;
    budget.set_limit(4);
    const auto info = budget.snapshot();
    if (info.limit != 4 || info.used != 8 || info.available != 0 || !info.overcommitted)
      return 1;
  }
  if (budget.used() != 0 || budget.snapshot().available != 4)
    return 1;
  auto* object = caors::make<int>(42);
  const auto value = *object;
  caors::destroy(object);
  auto block = caors::allocate_block(32, 16);
  const auto allocation = block.release();
  allocation.resource->deallocate(allocation.data, allocation.size, allocation.alignment);
  return value == 42 && !block && allocation.size == 32 && allocation.alignment == 16 ? 0 : 1;
}
