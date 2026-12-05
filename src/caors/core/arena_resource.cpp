// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/arena_resource.h"

#include "../memory/detail/internal.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>

namespace caors::core {

arena_resource::arena_resource(std::size_t initial_capacity, memory_resource* upstream)
    : upstream_(&memory::detail::resolve_resource(upstream)),
      initial_capacity_(memory::detail::normalize_size(initial_capacity)),
      next_capacity_(initial_capacity_) {}

arena_resource::arena_resource(std::span<std::byte> buffer, memory_resource* upstream)
    : arena_resource(buffer.empty() ? 64 * 1024 : buffer.size(), upstream) {
  initial_.memory = buffer.data();
  initial_.capacity = buffer.size();
}

arena_resource::~arena_resource() {
  assert(active_depth_ == 0 && "arena_resource 析构时仍存在活动作用域");
  release_all();
}

memory_resource* arena_resource::upstream_resource() const noexcept { return upstream_; }

std::size_t arena_resource::initial_capacity() const noexcept { return initial_capacity_; }

arena_resource::marker arena_resource::mark() noexcept {
  ++active_depth_;
  ++statistics_.mark_count;
  const std::uint64_t parent_id = active_marker_id_;
  ++marker_sequence_;
  if (marker_sequence_ == 0) {
    ++marker_sequence_;
  }
  active_marker_id_ = marker_sequence_;
  return marker{this,          current_,    current_->offset,  statistics_.bytes_in_use,
                active_depth_, generation_, active_marker_id_, parent_id};
}

void arena_resource::rewind(marker position) noexcept {
  const bool valid = position.owner_ == this && position.generation_ == generation_ &&
                     position.depth_ == active_depth_ && position.id_ == active_marker_id_ &&
                     active_depth_ != 0;
  assert(valid && "arena_resource marker 无效或未按后进先出顺序回滚");
  if (!valid) {
    return;
  }

  rewind_to(*position.chunk_, position.offset_);
  statistics_.bytes_in_use = position.bytes_in_use_;
  ++statistics_.rewind_count;
  active_marker_id_ = position.parent_id_;
  --active_depth_;
}

void arena_resource::rewind_to(chunk& target, std::size_t offset) noexcept {
  // 只清理标记之后实际使用过的块，保留链和分配地址供下轮复用。
  for (chunk* item = &target; item != current_;) {
    item = item->next;
    item->offset = 0;
  }
  target.offset = offset;
  current_ = &target;
}

void arena_resource::reset() noexcept {
  const bool valid = active_depth_ == 0;
  assert(valid && "arena_resource::reset 不能在活动作用域中调用");
  if (!valid) {
    return;
  }

  rewind_to(initial_, 0);
  statistics_.bytes_in_use = 0;
  ++generation_;
  ++statistics_.reset_count;
}

void arena_resource::release() noexcept {
  assert(active_depth_ == 0 && "arena_resource::release 不能在活动作用域中调用");
  if (active_depth_ != 0)
    return;
  release_all();
  ++generation_;
  ++statistics_.release_count;
}

std::size_t arena_resource::active_scope_count() const noexcept { return active_depth_; }

arena_resource_statistics arena_resource::statistics() const noexcept { return statistics_; }

void arena_resource::reset_statistics() noexcept {
  const std::size_t bytes_in_use = statistics_.bytes_in_use;
  const std::size_t chunk_count = statistics_.chunk_count;
  statistics_ = {};
  statistics_.bytes_in_use = bytes_in_use;
  statistics_.peak_bytes_in_use = bytes_in_use;
  statistics_.chunk_count = chunk_count;
  statistics_.peak_chunk_count = chunk_count;
}

void* arena_resource::do_allocate(std::size_t size, std::size_t alignment) {
  void* ptr = try_allocate(size, alignment);
  if (ptr == nullptr) {
    memory::detail::fail_bad_alloc();
  }
  return ptr;
}

void* arena_resource::try_allocate(std::size_t size, std::size_t alignment) noexcept {
  if (!memory::detail::is_power_of_two(alignment)) {
    return nullptr;
  }
  size = memory::detail::normalize_size(size);
  chunk* candidate = current_;
  for (; candidate != nullptr; candidate = candidate->next) {
    if (void* result = try_allocate_from(*candidate, size, alignment); result != nullptr) {
      current_ = candidate;
      return result;
    }
  }

  std::size_t required = 0;
  if (!memory::detail::try_checked_add(size, alignment - 1, required)) {
    return nullptr;
  }

  const bool large = required > next_capacity_;
  const std::size_t capacity = large ? required : next_capacity_;
  if (!try_add_chunk(capacity, large)) {
    return nullptr;
  }

  if (large) {
    ++statistics_.large_allocation_count;
  }
  current_ = tail_;
  return try_allocate_from(*current_, size, alignment);
}

void arena_resource::do_deallocate(void*, std::size_t, std::size_t) noexcept {}

bool arena_resource::do_is_equal(const memory_resource& other) const noexcept {
  return this == &other;
}

bool arena_resource::try_add_chunk(std::size_t capacity, bool large) noexcept {
  auto* added = static_cast<chunk*>(
      memory::detail::try_resource_allocate(*upstream_, sizeof(chunk), alignof(chunk)));
  if (added == nullptr) {
    return false;
  }

  void* memory =
      memory::detail::try_resource_allocate(*upstream_, capacity, memory::default_memory_alignment);
  if (memory == nullptr) {
    upstream_->deallocate(added, sizeof(chunk), alignof(chunk));
    return false;
  }

  std::construct_at(added);
  added->memory = memory;
  added->capacity = capacity;
  added->offset = 0;

  tail_->next = added;
  tail_ = added;
  ++statistics_.chunk_count;
  statistics_.peak_chunk_count = std::max(statistics_.peak_chunk_count, statistics_.chunk_count);

  if (!large) {
    if (next_capacity_ <= std::numeric_limits<std::size_t>::max() / 2) {
      next_capacity_ *= 2;
    } else {
      next_capacity_ = std::numeric_limits<std::size_t>::max();
    }
  }

  return true;
}

void* arena_resource::try_allocate_from(chunk& target, std::size_t size,
                                        std::size_t alignment) noexcept {
  const auto base = reinterpret_cast<std::uintptr_t>(target.memory);
  std::uintptr_t address = 0;
  if (!memory::detail::try_checked_add_address(base, target.offset, address)) {
    return nullptr;
  }

  std::uintptr_t aligned = 0;
  if (!memory::detail::try_align_up_address(address, alignment, aligned)) {
    return nullptr;
  }

  const std::size_t aligned_offset = static_cast<std::size_t>(aligned - base);
  std::size_t next_offset = 0;
  if (!memory::detail::try_checked_add(aligned_offset, size, next_offset) ||
      next_offset > target.capacity) {
    return nullptr;
  }

  const std::size_t previous_offset = target.offset;
  target.offset = next_offset;
  statistics_.bytes_in_use += next_offset - previous_offset;
  statistics_.peak_bytes_in_use = std::max(statistics_.peak_bytes_in_use, statistics_.bytes_in_use);
  return reinterpret_cast<void*>(aligned);
}

void arena_resource::release_all() noexcept {
  chunk* item = initial_.next;
  while (item != nullptr) {
    chunk* next = item->next;
    upstream_->deallocate(item->memory, item->capacity, memory::default_memory_alignment);
    upstream_->deallocate(item, sizeof(chunk), alignof(chunk));
    item = next;
  }

  initial_.next = nullptr;
  initial_.offset = 0;
  tail_ = current_ = &initial_;
  next_capacity_ = initial_capacity_;
  statistics_.bytes_in_use = 0;
  statistics_.chunk_count = 0;
}

arena_scope::arena_scope(arena_resource& resource) noexcept
    : resource_(&resource), marker_(resource.mark()) {}

arena_scope::~arena_scope() { resource_->rewind(marker_); }

memory_resource* arena_scope::resource() noexcept { return resource_; }

arena_resource& thread_scratch() noexcept {
  thread_local arena_resource resource;
  return resource;
}

} // namespace caors::core
