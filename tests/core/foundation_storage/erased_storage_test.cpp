// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/pmr.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

#include <cstddef>
#include <memory>
#include <memory_resource>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {

class storage_probe {
public:
  explicit storage_probe(std::pmr::memory_resource& resource) noexcept : resource_(&resource) {}
  storage_probe(const storage_probe&) = delete;
  storage_probe& operator=(const storage_probe&) = delete;
  storage_probe(storage_probe&& other) noexcept : resource_(other.resource_) { take(other); }
  ~storage_probe() { reset(); }

  const void* data() const noexcept { return data_; }

  template <typename T, typename... Args> void emplace(Args&&... args) {
    static_assert(std::is_nothrow_destructible_v<T>);
    // 先构造候选；参数可以引用当前值，构造异常时旧值仍然有效。
    storage_probe candidate(*resource_);
    if constexpr (fits_inline<T>) {
      candidate.data_ =
          std::construct_at(reinterpret_cast<T*>(candidate.bytes_), std::forward<Args>(args)...);
    } else {
      candidate.data_ =
          std::pmr::polymorphic_allocator<>{resource_}.new_object<T>(std::forward<Args>(args)...);
    }
    candidate.ops_ = &model<T>();
    reset();
    take(candidate);
  }

  bool clone_into(storage_probe& destination) const {
    if (!ops_) {
      destination.reset();
      return true;
    }
    return ops_->copy(destination, data_);
  }

private:
  // 仅作为原型容量；最终 ABI 和容量还需性能测量。
  static constexpr std::size_t capacity = 32;
  template <typename T>
  static constexpr bool fits_inline =
      sizeof(T) <= capacity && alignof(T) <= alignof(std::max_align_t) &&
      std::is_nothrow_move_constructible_v<T>;
  struct operations {
    void (*destroy)(void*, std::pmr::memory_resource*) noexcept;
    void* (*transfer)(void*, std::byte*) noexcept;
    bool (*copy)(storage_probe&, const void*);
  };

  template <typename T> static const operations& model() noexcept {
    static constexpr operations table{
        [](void* object, [[maybe_unused]] std::pmr::memory_resource* resource) noexcept {
          if constexpr (fits_inline<T>) {
            std::destroy_at(static_cast<T*>(object));
          } else {
            std::pmr::polymorphic_allocator<>{resource}.delete_object(static_cast<T*>(object));
          }
        },
        [](void* object, [[maybe_unused]] std::byte* bytes) noexcept -> void* {
          if constexpr (fits_inline<T>) {
            auto* source = static_cast<T*>(object);
            T* target = std::construct_at(reinterpret_cast<T*>(bytes), std::move(*source));
            std::destroy_at(source);
            return target;
          } else {
            return object;
          }
        },
        []([[maybe_unused]] storage_probe& target, [[maybe_unused]] const void* object) {
          if constexpr (std::is_copy_constructible_v<T>) {
            target.emplace<T>(*static_cast<const T*>(object));
            return true;
          } else {
            return false;
          }
        }};
    return table;
  }

  void take(storage_probe& other) noexcept {
    ops_ = std::exchange(other.ops_, nullptr);
    if (ops_) {
      data_ = ops_->transfer(std::exchange(other.data_, nullptr), bytes_);
    }
  }

  void reset() noexcept {
    if (ops_) {
      ops_->destroy(data_, resource_);
      ops_ = nullptr;
      data_ = nullptr;
    }
  }

  alignas(std::max_align_t) std::byte bytes_[capacity];
  std::pmr::memory_resource* resource_;
  const operations* ops_{};
  void* data_{};
};

struct heap_only {
  explicit heap_only(int& counter) : destroyed(counter) {}
  heap_only(heap_only&&) = delete;
  ~heap_only() { ++destroyed; }
  int& destroyed;
};

TEST_CASE("P04 - inline relocation changes address and heap transfer retains it") {
  caors::tracking_resource tracking;
  caors::pmr_resource_view resource(tracking);
  int destroyed = 0;
  {
    storage_probe source(resource);
    source.emplace<int>(17);
    const void* original = source.data();
    storage_probe destination(std::move(source));
    REQUIRE(source.data() == nullptr);
    CHECK(destination.data() != original);
    CHECK(*static_cast<const int*>(destination.data()) == 17);
    CHECK(tracking.statistics().allocation_count == 0);
    REQUIRE(destination.clone_into(destination));
    CHECK(*static_cast<const int*>(destination.data()) == 17);

    source.emplace<heap_only>(destroyed);
    const void* heap = source.data();
    storage_probe moved(std::move(source));
    CHECK(source.data() == nullptr);
    CHECK(moved.data() == heap);
    CHECK_FALSE(moved.clone_into(destination));
    CHECK(*static_cast<const int*>(destination.data()) == 17);
    CHECK(tracking.statistics().allocation_count == 1);
  }
  CHECK(destroyed == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

#if CAORS_HAS_EXCEPTIONS
struct alignas(64) throwing_copy {
  explicit throwing_copy(const bool& flag) noexcept : fail(flag) {}
  throwing_copy(const throwing_copy& other) : fail(other.fail) {
    if (fail) {
      throw std::runtime_error("copy failed");
    }
  }
  const bool& fail;
};

TEST_CASE("P04 - failed explicit clone preserves source and destination") {
  caors::tracking_resource tracking;
  caors::pmr_resource_view resource(tracking);
  {
    bool fail = true;
    storage_probe source(resource);
    source.emplace<throwing_copy>(fail);
    storage_probe destination(resource);
    destination.emplace<int>(31);
    const void* original = source.data();
    const auto before = tracking.statistics();
    REQUIRE_THROWS_AS(source.clone_into(destination), std::runtime_error);
    CHECK(source.data() == original);
    CHECK(*static_cast<const int*>(destination.data()) == 31);
    const auto after = tracking.statistics();
    CHECK(after.bytes_in_use == before.bytes_in_use);
    CHECK(after.deallocation_count == before.deallocation_count + 1);
    fail = false;
    REQUIRE(source.clone_into(destination));
    CHECK(source.data() == original);
    CHECK(destination.data() != original);
    CHECK_FALSE(static_cast<const throwing_copy*>(destination.data())->fail);
  }
  CHECK(tracking.statistics().bytes_in_use == 0);
}
#endif

} // namespace
