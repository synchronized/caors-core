// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <vector>

namespace {
// 单线程实验用插件资源，建立独立于 C++ 全局 new 的显式分配路径。
class plugin_resource final : public std::pmr::memory_resource {
public:
  unsigned allocations{};
  unsigned releases{};
  unsigned destructors{};

  bool owns(const void* p) const noexcept {
    const auto addr = reinterpret_cast<std::uintptr_t>(p);
    const auto begin = reinterpret_cast<std::uintptr_t>(bytes_.data());
    return addr >= begin && addr - begin < bytes_.size();
  }

private:
  // 固定后备区属于插件，空间不足即失败；池可复用归还的块。
  alignas(64) std::array<std::byte, 128 * 1024> bytes_{};
  std::pmr::monotonic_buffer_resource arena_{bytes_.data(), bytes_.size(),
                                             std::pmr::null_memory_resource()};
  std::pmr::unsynchronized_pool_resource pool_{{4, 2048}, &arena_};

  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    void* ptr = pool_.allocate(bytes, alignment);
    ++allocations;
    return ptr;
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) noexcept override {
    pool_.deallocate(ptr, bytes, alignment);
    ++releases;
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

plugin_resource storage;
struct construction_failed {};

struct alignas(64) payload {
  explicit payload(bool fail) : elements(256, 7, &storage) {
    if (fail)
      throw construction_failed{};
  }
  ~payload() { ++storage.destructors; }
  std::pmr::vector<int> elements;
};
} // namespace

extern "C" void* plugin_create(bool fail) noexcept {
  std::pmr::polymorphic_allocator<payload> allocator{&storage};
  // new_object 从指定资源申请对齐存储、原位构造，并在构造失败时归还存储。
  try {
    return allocator.new_object<payload>(fail);
  } catch (...) {
    return nullptr;
  }
}

extern "C" void plugin_destroy(void* handle) noexcept {
  std::pmr::polymorphic_allocator<payload>{&storage}.delete_object(static_cast<payload*>(handle));
}

extern "C" bool plugin_valid(void* handle) noexcept {
  const auto* ptr = static_cast<const payload*>(handle);
  return ptr && storage.owns(ptr) && storage.owns(ptr->elements.data()) &&
         reinterpret_cast<std::uintptr_t>(ptr) % alignof(payload) == 0 &&
         ptr->elements.get_allocator().resource() == &storage && ptr->elements.size() == 256 &&
         ptr->elements.back() == 7;
}

extern "C" bool plugin_counts_match(unsigned completed) noexcept {
  return storage.allocations >= 2 && storage.releases == storage.allocations &&
         storage.destructors == completed;
}
