// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"

#include <cstddef>
#include <functional>

namespace caors::memory::detail {
// 只在显式 trim 时对两条侵入式链表做归并排序。常规分配和归还仍只读写链头。
template <class Node, class Address> Node* sort_pool_list(Node* head, Address address) noexcept {
  if (!head || !head->next)
    return head;
  auto* middle = head;
  for (auto* fast = head->next; fast && fast->next; fast = fast->next->next)
    middle = middle->next;
  auto* right = middle->next;
  middle->next = nullptr;
  auto* left = sort_pool_list(head, address);
  right = sort_pool_list(right, address);
  Node* result = nullptr;
  auto** tail = &result;
  while (left && right) {
    auto*& next = std::less<const void*>{}(address(left), address(right)) ? left : right;
    *tail = next;
    next = next->next;
    tail = &(*tail)->next;
  }
  *tail = left ? left : right;
  return result;
}

struct pool_trim_count {
  std::size_t chunks{};
  std::size_t bytes{};
};

template <class Chunk, class Block>
pool_trim_count trim_pool_chunks(Chunk*& chunks, Block*& free_blocks, std::size_t stride,
                                 std::size_t alignment, memory_resource& upstream) noexcept {
  if (!free_blocks)
    return {};
  chunks = sort_pool_list(chunks, [](Chunk* c) { return c->memory; });
  free_blocks = sort_pool_list(free_blocks, [](Block* b) { return b; });
  auto** range = &free_blocks;
  auto** link = &chunks;
  pool_trim_count removed;
  while (*link && *range) {
    auto* chunk = *link;
    auto* end = static_cast<std::byte*>(chunk->memory) + chunk->bytes;
    auto** after = range;
    std::size_t count = 0;
    while (*after && std::less<const void*>{}(*after, end)) {
      ++count;
      after = &(*after)->next;
    }
    if (count == chunk->bytes / stride) {
      // 先摘除整个空闲区间；after 本身可能指向即将归还的内存。
      *range = *after;
      *link = chunk->next;
      ++removed.chunks;
      removed.bytes += chunk->bytes;
      upstream.deallocate(chunk->memory, chunk->bytes, alignment);
      upstream.deallocate(chunk, sizeof(Chunk), alignof(Chunk));
    } else {
      range = after;
      link = &chunk->next;
    }
  }
  return removed;
}
} // namespace caors::memory::detail
