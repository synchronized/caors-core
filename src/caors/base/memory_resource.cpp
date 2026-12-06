// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include "../detail/process_lifetime.h"
#include "detail/heap_upstream.h"

#include "caors/config.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace caors::base {
namespace {

[[noreturn]] void allocation_failure() {
#if CAORS_HAS_EXCEPTIONS
  throw std::bad_alloc{};
#else
  std::abort();
#endif
}

class tagged_resource;
constinit std::atomic<tagged_resource*> named_resources{nullptr};

class tagged_resource final : public std::pmr::memory_resource {
public:
  // 在两个登记索引均已成功后由唯一写者发布；节点在进程内不会移除。
  void publish() noexcept {
    next_ = named_resources.load(std::memory_order_relaxed);
    named_resources.store(this, std::memory_order_release);
  }

  [[nodiscard]] memory_tag_statistics statistics() const noexcept {
    return {live_.load(std::memory_order_relaxed), peak_.load(std::memory_order_relaxed),
            allocations_.load(std::memory_order_relaxed), frees_.load(std::memory_order_relaxed)};
  }

  [[nodiscard]] void* allocate_heap(std::size_t bytes, std::size_t alignment) {
    return allocate_block(bytes, alignment, heap_header{this, bytes, alignment});
  }

  static void free_heap(void* ptr) noexcept {
    if (ptr) {
      const auto header = block_header<heap_header>(ptr);
      release_block<heap_header>(ptr, header.bytes, header.alignment, header.origin);
    }
  }

private:
  struct pmr_header {
    tagged_resource* origin;
  };

  struct heap_header {
    tagged_resource* origin;
    std::size_t bytes;
    std::size_t alignment;
  };

  template <typename Header> static Header& block_header(void* ptr) noexcept {
    return *std::launder(reinterpret_cast<Header*>(static_cast<std::byte*>(ptr) - sizeof(Header)));
  }

  template <typename Header> static std::size_t prefix_size(std::size_t alignment) noexcept {
    return (sizeof(Header) + alignment - 1) & ~(alignment - 1);
  }

  // 头紧邻载荷，其前面允许存在对齐填充。普通堆从头恢复大小和对齐，PMR 由释放者传回。
  template <typename Header>
  void* allocate_block(std::size_t bytes, std::size_t alignment, Header header) {
    if (!std::has_single_bit(alignment)) {
      allocation_failure();
    }
    alignment = std::max(alignment, alignof(Header));
    const auto prefix = prefix_size<Header>(alignment);
    const auto payload = std::max(bytes, std::size_t{1});
    // 头部和载荷位于同一块字节存储，块内偏移必须可以用 ptrdiff_t 表示。
    constexpr auto max_block = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
    if (prefix > max_block || payload > max_block - prefix) {
      allocation_failure();
    }
    void* block = detail::heap_upstream().allocate(prefix + payload, alignment);
    auto* ptr = static_cast<std::byte*>(block) + prefix;
    ::new (static_cast<void*>(ptr - sizeof(Header))) Header(header);
    allocations_.fetch_add(1, std::memory_order_relaxed);
    const auto live = live_.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    auto peak = peak_.load(std::memory_order_relaxed);
    while (peak < live && !peak_.compare_exchange_weak(peak, live, std::memory_order_relaxed)) {
    }
    return ptr;
  }

  template <typename Header>
  static void release_block(void* ptr, std::size_t bytes, std::size_t alignment,
                            tagged_resource* origin) noexcept {
    alignment = std::max(alignment, alignof(Header));
    const auto prefix = prefix_size<Header>(alignment);
    void* block = static_cast<std::byte*>(ptr) - prefix;
    origin->live_.fetch_sub(bytes, std::memory_order_relaxed);
    origin->frees_.fetch_add(1, std::memory_order_relaxed);
    detail::heap_upstream().deallocate(block, prefix + std::max(bytes, std::size_t{1}), alignment);
  }

  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    return allocate_block(bytes, alignment, pmr_header{this});
  }

  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    release_block<pmr_header>(ptr, bytes, alignment, block_header<pmr_header>(ptr).origin);
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    if (&other == &default_resource()) {
      return true;
    }
    // 按本 Runtime 已发布的实际地址判断，可安全查询外部 PMR，无需 RTTI。
    for (auto* peer = named_resources.load(std::memory_order_acquire); peer; peer = peer->next_) {
      if (peer == &other) {
        return true;
      }
    }
    return false;
  }

  tagged_resource* next_ = nullptr;
  std::atomic<std::size_t> live_{}, peak_{}, allocations_{}, frees_{};
};

struct named_resource {
  explicit named_resource(std::uint32_t number) noexcept : id(number) {}
  const std::uint32_t id;
  tagged_resource resource;
};

class tag_registry {
public:
  std::uint32_t intern(std::string_view name) {
    std::lock_guard lock(mutex_);
    auto pos = names_.lower_bound(name);
    if (pos != names_.end() && pos->first == name) {
      return pos->second.id;
    }
#ifdef CAORS_P01_TAG_LIMIT
    constexpr std::uint32_t max_tag = CAORS_P01_TAG_LIMIT;
#else
    constexpr auto max_tag = std::numeric_limits<std::uint32_t>::max();
#endif
    if (by_id_.size() >= max_tag) {
      allocation_failure();
    }
    const auto id = static_cast<std::uint32_t>(by_id_.size() + 1);
    pos = names_.try_emplace(pos, std::pmr::string{name, names_.get_allocator().resource()}, id);
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      by_id_.push_back(&pos->second.resource);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      names_.erase(pos);
      throw;
    }
#endif
    pos->second.resource.publish();
    return id;
  }

  tagged_resource& lookup(std::uint32_t id) {
    std::lock_guard lock(mutex_);
    return *by_id_.at(id - 1);
  }

private:
  std::mutex mutex_;
  // 登记本身走未统计的原生资源，避免递归。map 节点在进程内保留稳定地址。
  std::pmr::map<std::pmr::string, named_resource, std::less<>> names_{&detail::heap_upstream()};
  std::pmr::vector<tagged_resource*> by_id_{&detail::heap_upstream()};
};

tagged_resource& tag_resource(memory_tag tag) {
  if (tag == memory_tag{}) {
    return caors::detail::process_lifetime_instance<tagged_resource>();
  }
  return caors::detail::process_lifetime_instance<tag_registry>().lookup(tag.value());
}

} // namespace

void* allocate(std::size_t bytes, std::size_t alignment, memory_tag tag) {
  return tag_resource(tag).allocate_heap(bytes, alignment);
}

void deallocate(void* ptr) noexcept { tagged_resource::free_heap(ptr); }

memory_tag register_memory_tag(std::string_view name) {
  if (name.empty()) {
    return {};
  }
  return memory_tag{caors::detail::process_lifetime_instance<tag_registry>().intern(name)};
}

memory_resource& default_resource() noexcept {
  return caors::detail::process_lifetime_instance<tagged_resource>();
}

memory_resource& resource(memory_tag tag) { return tag_resource(tag); }

memory_tag_statistics statistics(memory_tag tag) { return tag_resource(tag).statistics(); }

} // namespace caors::base
