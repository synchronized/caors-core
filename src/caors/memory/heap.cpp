// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/heap.h"
#include "caors/memory/default_resource.h"

#include "../detail/process_lifetime.h"
#include "cumulative_counter.h"

#include "caors/base/config.h"
#include "caors/platform/detection.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

#if CAORS_PLATFORM_WINDOWS
#include <malloc.h>
#endif

namespace caors {
namespace {

[[noreturn]] void allocation_failure() {
#if CAORS_HAS_EXCEPTIONS
  throw std::bad_alloc{};
#else
  std::abort();
#endif
}

// 宿主可将全局 new/delete 委托给普通堆。载荷和标签表必须绕开这些替换函数。
class native_resource final : public std::pmr::memory_resource {
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    bytes = std::max(bytes, std::size_t{1});
    alignment = std::max(alignment, alignof(void*));
#if CAORS_PLATFORM_WINDOWS
    if (void* ptr = _aligned_malloc(bytes, alignment))
      return ptr;
#else
    void* ptr = nullptr;
    if (posix_memalign(&ptr, alignment, bytes) == 0)
      return ptr;
#endif
    allocation_failure();
  }

  void do_deallocate(void* ptr, std::size_t, std::size_t) override {
#if CAORS_PLATFORM_WINDOWS
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

memory_resource& heap_upstream() noexcept {
  return caors::detail::process_lifetime_instance<native_resource>();
}

// 下标是本 Runtime 的保留编号。对应资源在静态存储中，无需初始化动态登记表。
constexpr std::array<std::string_view, 3> fixed_names{"", "caors.string_name",
                                                      "caors.type_identity"};
constexpr auto first_dynamic_id = static_cast<std::uint32_t>(fixed_names.size());
constexpr auto max_dynamic_entries =
    std::numeric_limits<std::uint32_t>::max() - (first_dynamic_id - 1);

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
    void* block = heap_upstream().allocate(prefix + payload, alignment);
    auto* ptr = static_cast<std::byte*>(block) + prefix;
    ::new (static_cast<void*>(ptr - sizeof(Header))) Header(header);
    detail::add_saturating(allocations_, 1);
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
    detail::add_saturating(origin->frees_, 1);
    heap_upstream().deallocate(block, prefix + std::max(bytes, std::size_t{1}), alignment);
  }

  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    return allocate_block(bytes, alignment, pmr_header{this});
  }

  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    release_block<pmr_header>(ptr, bytes, alignment, block_header<pmr_header>(ptr).origin);
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

  tagged_resource* next_ = nullptr;
  std::atomic<std::size_t> live_{}, peak_{};
  std::atomic<std::uint64_t> allocations_{}, frees_{};
};

auto& fixed_resources() noexcept {
  return caors::detail::process_lifetime_instance<
      std::array<tagged_resource, fixed_names.size()>>();
}

bool tagged_resource::do_is_equal(const std::pmr::memory_resource& other) const noexcept {
  for (const auto& fixed : fixed_resources()) {
    if (&fixed == &other)
      return true;
  }
  // 按本 Runtime 已发布的实际地址判断，可安全查询外部 PMR，无需 RTTI。
  for (auto* peer = named_resources.load(std::memory_order_acquire); peer; peer = peer->next_) {
    if (peer == &other)
      return true;
  }
  return false;
}

struct named_resource {
  explicit named_resource(std::uint32_t number) noexcept : id(number) {}
  const std::uint32_t id;
  tagged_resource resource;
};

class tag_registry {
  using name_table = std::pmr::map<std::pmr::string, named_resource, std::less<>>;

public:
  memory_tag_table_stats statistics() {
    std::lock_guard lock(mutex_);
    return {limits_, by_id_.size(), longest_name_bytes_};
  }

  std::error_code set_limits(memory_tag_limits limits) {
    std::lock_guard lock(mutex_);
    if (limits.max_entries > max_dynamic_entries || limits.max_entries < by_id_.size() ||
        limits.max_name_bytes < longest_name_bytes_)
      return std::make_error_code(std::errc::invalid_argument);
    limits_ = limits;
    return {};
  }

  result<std::uint32_t, std::error_code> intern(std::string_view name) {
    std::lock_guard lock(mutex_);
    if (name.size() > limits_.max_name_bytes)
      return unexpected{std::make_error_code(std::errc::value_too_large)};
    auto pos = names_.lower_bound(name);
    if (pos != names_.end() && pos->first == name) {
      return pos->second.id;
    }
    if (by_id_.size() >= limits_.max_entries || by_id_.size() >= by_id_.max_size())
      return unexpected{std::make_error_code(std::errc::no_buffer_space)};
    const auto id = static_cast<std::uint32_t>(by_id_.size() + first_dynamic_id);
    std::pmr::string key{names_.get_allocator().resource()};
    if (name.size() > key.max_size())
      return unexpected{std::make_error_code(std::errc::value_too_large)};
    key.assign(name);
    pos = names_.try_emplace(pos, std::move(key), id);
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      by_id_.push_back(&*pos);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      names_.erase(pos);
      throw;
    }
#endif
    longest_name_bytes_ = std::max(longest_name_bytes_, name.size());
    pos->second.resource.publish();
    return id;
  }

  name_table::value_type& lookup(std::uint32_t id) {
    std::lock_guard lock(mutex_);
    return *by_id_.at(id - first_dynamic_id);
  }

private:
  std::mutex mutex_;
  memory_tag_limits limits_;
  std::size_t longest_name_bytes_ = 0;
  // 登记本身走未统计的原生资源，避免递归。map 节点在进程内保留稳定地址。
  name_table names_{&heap_upstream()};
  std::pmr::vector<name_table::value_type*> by_id_{&heap_upstream()};
};

tagged_resource& tag_resource(memory_tag tag) {
  if (tag.value() < first_dynamic_id)
    return fixed_resources()[tag.value()];
  auto& entry = caors::detail::process_lifetime_instance<tag_registry>().lookup(tag.value());
  return entry.second.resource;
}

} // namespace

void* heap_allocate(std::size_t bytes, std::size_t alignment, memory_tag tag) {
  return tag_resource(tag).allocate_heap(bytes, alignment);
}

void heap_deallocate(void* ptr) noexcept { tagged_resource::free_heap(ptr); }

memory_tag_table_stats memory_tag_table_statistics() {
  return caors::detail::process_lifetime_instance<tag_registry>().statistics();
}

std::error_code set_memory_tag_limits(memory_tag_limits limits) {
  return caors::detail::process_lifetime_instance<tag_registry>().set_limits(limits);
}

result<memory_tag, std::error_code> try_register_memory_tag(std::string_view name) {
  for (std::uint32_t id = 0; id < first_dynamic_id; ++id) {
    if (name == fixed_names[id])
      return memory_tag{id};
  }
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto id = caors::detail::process_lifetime_instance<tag_registry>().intern(name);
    if (!id)
      return unexpected{id.error()};
    return memory_tag{*id};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{std::make_error_code(std::errc::not_enough_memory)};
  }
#endif
}

memory_tag register_memory_tag(std::string_view name) {
  auto tag = try_register_memory_tag(name);
  if (tag)
    return *tag;
#if CAORS_HAS_EXCEPTIONS
  if (tag.error() != std::errc::not_enough_memory)
    throw std::system_error(tag.error());
#endif
  allocation_failure();
}

memory_resource& default_resource() noexcept { return fixed_resources().front(); }

std::string_view memory_tag_name(memory_tag tag) {
  if (tag.value() < first_dynamic_id)
    return fixed_names[tag.value()];
  return caors::detail::process_lifetime_instance<tag_registry>().lookup(tag.value()).first;
}

memory_resource& resource(memory_tag tag) { return tag_resource(tag); }

memory_tag_statistics statistics(memory_tag tag) { return tag_resource(tag).statistics(); }

} // namespace caors
