// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::containers {
namespace detail {
[[nodiscard]] CAORS_API std::uint64_t next_slot_map_domain();
[[noreturn]] CAORS_API void slot_map_index_exhausted();

// 最后一代擦除后将槽永久退休；任何失效句柄都不能再次命中。
constexpr bool advance_slot_generation(std::uint32_t& generation) noexcept {
  if (generation == (std::numeric_limits<std::uint32_t>::max)())
    return false;
  ++generation;
  return true;
}
} // namespace detail

/** @brief 用当前 Runtime 内的句柄定位稠密存储的元素。调用方同步所有写操作。
 *  T 须支持无异常移动构造、移动赋值和析构。扩容或擦除可能使元素指针失效。
 *  容器移动构造转移原有句柄，源容器再次插入时取得新域。资源须活过容器。
 */
template <class T>
  requires(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_destructible_v<T>)
class slot_map {
  using index = std::uint32_t;
  static constexpr index none = (std::numeric_limits<index>::max)();
  struct slot {
    index position = none;
    index next_free = none;
    std::uint32_t generation = 1;
  };
  struct entry {
    template <class... Args>
    entry(index owner_index, memory::allocator<T> alloc, Args&&... args)
        : value(std::make_obj_using_allocator<T>(alloc, std::forward<Args>(args)...)),
          owner(owner_index) {}
    T value;
    index owner;
  };

public:
  /** @brief 仅可交给所属容器或其移动目标。默认句柄无效，寿命限于本次 Runtime。 */
  class handle {
    friend class slot_map;

  public:
    constexpr handle() noexcept = default;
    friend constexpr bool operator==(handle, handle) noexcept = default;

  private:
    constexpr handle(std::uint64_t domain, index i, std::uint32_t generation) noexcept
        : domain_(domain), index_(i), generation_(generation) {}
    std::uint64_t domain_{};
    index index_{none};
    std::uint32_t generation_{};
  };

  /** @brief 从 Runtime 自动取号。空资源指针选择 CAORS 固定默认资源。 */
  explicit slot_map(caors::memory::memory_resource* resource = nullptr)
      : domain_(detail::next_slot_map_domain()), slots_(memory::allocator<slot>(resource)),
        dense_(memory::allocator<entry>(resource)) {}
  slot_map(const slot_map&) = delete;
  slot_map& operator=(const slot_map&) = delete;
  /** @brief 接管资源、元素与句柄域。源对象为空且可再次使用。 */
  slot_map(slot_map&& other) noexcept
      : domain_(std::exchange(other.domain_, 0)), free_(std::exchange(other.free_, none)),
        slots_(std::move(other.slots_)), dense_(std::move(other.dense_)) {}
  slot_map& operator=(slot_map&&) = delete;

  /** @brief 原位构造成功后发布句柄。分配或构造抛出时保留已有句柄，空闲容量可保留。 */
  template <class... Args> handle emplace(Args&&... args) {
    if (!domain_)
      domain_ = detail::next_slot_map_domain();
    if (free_ == none) {
      if (slots_.size() == none)
        detail::slot_map_index_exhausted();
      slots_.emplace_back();
      free_ = static_cast<index>(slots_.size() - 1);
    }
    // 直到元素构造成功才摘除空闲槽；失败重试可复用此槽。
    const auto i = free_;
    dense_.emplace_back(i, memory::allocator<T>(dense_.get_allocator()),
                        std::forward<Args>(args)...);
    auto& s = slots_[i];
    free_ = s.next_free;
    s.position = static_cast<index>(dense_.size() - 1);
    return {domain_, i, s.generation};
  }

  /** @brief 借用元素；过期、跨域或默认句柄返回空。 */
  [[nodiscard]] const T* get(handle h) const noexcept {
    if (h.domain_ != domain_ || h.index_ >= slots_.size())
      return nullptr;
    const auto& s = slots_[h.index_];
    return s.position != none && s.generation == h.generation_
               ? std::addressof(dense_[s.position].value)
               : nullptr;
  }
  /** @brief 借用可写元素，失效规则同只读查询。 */
  [[nodiscard]] T* get(handle h) noexcept { return const_cast<T*>(std::as_const(*this).get(h)); }

  /** @brief 擦除一个有效元素，用末元素填补空位；无效句柄返回 false。 */
  bool erase(handle h) noexcept {
    if (!get(h))
      return false;
    auto& s = slots_[h.index_];
    if (s.position != dense_.size() - 1) {
      auto& moved = dense_[s.position];
      moved = std::move(dense_.back());
      slots_[moved.owner].position = s.position;
    }
    dense_.pop_back();
    s.position = none;
    if (detail::advance_slot_generation(s.generation)) {
      s.next_free = free_;
      free_ = h.index_;
    }
    return true;
  }
  /** @brief 销毁全部元素并使其句柄失效，保留存储容量。 */
  void clear() noexcept {
    while (!dense_.empty()) {
      const auto i = dense_.back().owner;
      erase({domain_, i, slots_[i].generation});
    }
  }
  /** @brief 当前元素数量。 */
  [[nodiscard]] std::size_t size() const noexcept { return dense_.size(); }

private:
  std::uint64_t domain_;
  index free_ = none;
  containers::vector<slot> slots_;
  containers::vector<entry> dense_;
};
} // namespace caors::containers
