// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/map.h"
#include "caors/base/small_vector.h"
#include "caors/base/string.h"
#include "caors/base/vector.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <utility>

namespace {
namespace base = caors::base;
using resource = std::pmr::memory_resource;

// 每个后备区代表插件私有堆。独立记录分配与释放的指针、大小、对齐和来源视图。
struct heap {
  struct record {
    void* ptr{};
    std::size_t size{}, alignment{};
    const resource* origin{};
  };
  alignas(128) std::array<std::byte, 65536> buffer{};
  std::pmr::monotonic_buffer_resource arena{buffer.data(), buffer.size(),
                                            std::pmr::null_memory_resource()};
  std::array<record, 128> blocks{};
  unsigned cross_frees = 0;
  bool fail_next = false;

  ~heap() {
    for (auto& block : blocks)
      if (block.ptr)
        std::abort();
  }

  bool owns(const void* ptr) const noexcept {
    const auto address = reinterpret_cast<std::uintptr_t>(ptr);
    const auto start = reinterpret_cast<std::uintptr_t>(buffer.data());
    return address >= start && address - start < buffer.size();
  }
};

class view final : public resource {
public:
  explicit view(heap& storage) : storage_(storage) {}

private:
  heap& storage_;
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (std::exchange(storage_.fail_next, false))
      throw std::bad_alloc{};
    for (auto& block : storage_.blocks) {
      if (!block.ptr) {
        block = {storage_.arena.allocate(bytes, alignment), bytes, alignment, this};
        return block.ptr;
      }
    }
    throw std::bad_alloc{};
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    for (auto& block : storage_.blocks) {
      if (block.ptr == ptr && block.size == bytes && block.alignment == alignment) {
        storage_.cross_frees += block.origin != this;
        storage_.arena.deallocate(ptr, bytes, alignment);
        block = {};
        return;
      }
    }
    std::abort();
  }
  bool do_is_equal(const resource& other) const noexcept override {
    const auto* peer = dynamic_cast<const view*>(&other);
    return peer && &peer->storage_ == &storage_;
  }
};

// 实验只覆盖固定分配器的容器；在执行成员 swap 之前拒绝不等价资源。
template <class C> bool checked_swap(C& lhs, C& rhs) {
  static_assert(
      !std::allocator_traits<typename C::allocator_type>::propagate_on_container_swap::value);
  if (lhs.get_allocator() != rhs.get_allocator())
    return false;
  lhs.swap(rhs);
  return true;
}

template <class C> bool at(const C& rows, resource& expected, char value) {
  return rows.size() == 1 && rows.get_allocator().resource() == &expected &&
         rows.front().get_allocator().resource() == &expected && rows.front().size() == 256 &&
         rows.front().front() == value;
}

template <class C> bool sequence(resource& copy_default) {
  using alloc = typename C::allocator_type;
  heap target;
  view b(target), equivalent_b(target);
  std::optional<C> kept;
  {
    heap source;
    view a(source);
    C original{alloc{&a}};
    original.emplace_back(256, 'a');
    if (!at(original, a, 'a') || !source.owns(original.data()) ||
        !source.owns(original.front().data()))
      return false;
    C implicit(original);
    C copy(original, alloc{&b});
    C moved(std::move(original));
    if (!at(implicit, copy_default, 'a') || !at(copy, b, 'a') || !at(moved, a, 'a'))
      return false;
    C assigned{alloc{&b}};
    assigned = moved;
    if (!at(assigned, b, 'a'))
      return false;
    if (checked_swap(moved, assigned) || !at(moved, a, 'a') || !at(assigned, b, 'a'))
      return false;
    assigned = std::move(moved);
    if (!at(assigned, b, 'a') || !target.owns(assigned.front().data()))
      return false;
    C peer{alloc{&equivalent_b}};
    auto* previous = assigned.data();
    if (!checked_swap(peer, assigned) || peer.data() != previous ||
        peer.get_allocator().resource() != &equivalent_b ||
        peer.front().get_allocator().resource() != &b)
      return false;
    C outgoing{alloc{&a}};
    outgoing.emplace_back(256, 'z');
    kept.emplace(std::move(outgoing), alloc{&b});
  }
  return at(*kept, b, 'z') && target.owns(kept->data()) && target.owns(kept->front().data()) &&
         target.cross_frees > 0;
}

struct rejected {};
struct asset {
  using allocator_type = base::allocator<int>;
  base::vector<int> levels;
  asset(bool fail, allocator_type alloc) : levels(32, 7, alloc) {
    if (fail)
      throw rejected{};
  }
};

bool map_nodes() {
  using table = base::map<base::string, asset>;
  heap storage;
  view a(storage);
  table entries{table::allocator_type{&a}};
  base::string key(256, 'k');
  const auto pos = entries.try_emplace(key, false).first;
  if (!storage.owns(pos->first.data()) || !storage.owns(pos->second.levels.data()) ||
      pos->second.levels.get_allocator().resource() != &a)
    return false;
  key.front() = 'x';
  try {
    entries.try_emplace(key, true);
    return false;
  } catch (const rejected&) {
  }
  return entries.size() == 1 && entries.try_emplace(key, false).second;
}

struct move_only {
  explicit move_only(int v) : value(v) {}
  move_only(move_only&&) noexcept = default;
  move_only& operator=(move_only&&) noexcept = default;
  int value;
};

bool small_growth() {
  heap source, target;
  view a(source), b(target);
  base::small_vector<base::string, 1> labels(a);
  labels.emplace_back(256, 'a');
  source.fail_next = true;
  try {
    labels.emplace_back(256, 'b');
    return false;
  } catch (const std::bad_alloc&) {
  }
  if (!labels.uses_inline_storage() || !at(labels, a, 'a') || !source.owns(labels.front().data()))
    return false;
  labels.emplace_back(256, 'b');
  if (!source.owns(labels.data()) || !source.owns(labels.back().data()))
    return false;
  base::small_vector<move_only, 1> values(a);
  values.emplace_back(1);
  values.emplace_back(2);
  decltype(values) moved(std::move(values), decltype(values)::allocator_type{b});
  return moved.size() == 2 && moved.back().value == 2 && target.owns(moved.data());
}
} // namespace

extern "C" bool plugin_check(const char* test) {
  const std::string_view mode{test};
  if (mode == "caors")
    return sequence<base::vector<base::string>>(base::default_resource());
  if (mode == "standard")
    return sequence<std::pmr::vector<std::pmr::string>>(*std::pmr::get_default_resource());
  if (mode == "map")
    return map_nodes();
  return mode == "small" && small_growth();
}
