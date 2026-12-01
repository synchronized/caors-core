// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/memory_resource.h"

#include "../detail/process_lifetime.h"

#include "caors/config.h"

#include <algorithm>
#include <atomic>
#include <bit>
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

private:
  struct header {
    tagged_resource* origin;
  };

  // PMR 释放时带回原大小和对齐，头只需记录原标签。补齐前缀后载荷仍满足过对齐要求。
  static std::size_t prefix_size(std::size_t alignment) noexcept {
    return (sizeof(header) + alignment - 1) & ~(alignment - 1);
  }

  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (!std::has_single_bit(alignment)) {
      allocation_failure();
    }
    alignment = std::max(alignment, alignof(header));
    const auto prefix = prefix_size(alignment);
    const auto payload = std::max(bytes, std::size_t{1});
    if (payload > std::numeric_limits<std::size_t>::max() - prefix) {
      allocation_failure();
    }
    void* block = std::pmr::new_delete_resource()->allocate(prefix + payload, alignment);
    ::new (block) header{this};
    allocations_.fetch_add(1, std::memory_order_relaxed);
    const auto live = live_.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    auto peak = peak_.load(std::memory_order_relaxed);
    while (peak < live && !peak_.compare_exchange_weak(peak, live, std::memory_order_relaxed)) {
    }
    return static_cast<std::byte*>(block) + prefix;
  }

  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    alignment = std::max(alignment, alignof(header));
    const auto prefix = prefix_size(alignment);
    void* block = static_cast<std::byte*>(ptr) - prefix;
    auto* origin = static_cast<header*>(block)->origin;
    origin->live_.fetch_sub(bytes, std::memory_order_relaxed);
    origin->frees_.fetch_add(1, std::memory_order_relaxed);
    std::pmr::new_delete_resource()->deallocate(block, prefix + std::max(bytes, std::size_t{1}),
                                                alignment);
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
    if (by_id_.size() >= std::numeric_limits<std::uint32_t>::max()) {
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
  std::pmr::map<std::pmr::string, named_resource, std::less<>> names_{
      std::pmr::new_delete_resource()};
  std::pmr::vector<tagged_resource*> by_id_{std::pmr::new_delete_resource()};
};

tagged_resource& tag_resource(memory_tag tag) {
  if (tag == memory_tag{}) {
    return caors::detail::process_lifetime_instance<tagged_resource>();
  }
  return caors::detail::process_lifetime_instance<tag_registry>().lookup(tag.value());
}

} // namespace

memory_tag register_memory_tag(std::string_view name) {
  if (name.empty()) {
    return {};
  }
  return memory_tag{caors::detail::process_lifetime_instance<tag_registry>().intern(name)};
}

std::pmr::memory_resource& default_resource() noexcept {
  return caors::detail::process_lifetime_instance<tagged_resource>();
}

std::pmr::memory_resource& resource(memory_tag tag) { return tag_resource(tag); }

memory_tag_statistics statistics(memory_tag tag) { return tag_resource(tag).statistics(); }

} // namespace caors::base
