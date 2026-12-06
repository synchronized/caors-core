// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "domain.h"

#include <cstdint>
#include <limits>
#include <memory_resource>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace p13 {
// 小代数只用于缩短耗尽测试，常规句柄使用 32 位代数。
template <class T, class Generation = std::uint32_t>
  requires(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_destructible_v<T>)
class slot_map {
  using index = std::uint32_t;
  static constexpr index none = std::numeric_limits<index>::max();
  struct slot {
    index position = none;
    index next_free = none;
    Generation generation = 1;
  };
  struct entry {
    template <class... Args>
    entry(index i, Args&&... args) : value(std::forward<Args>(args)...), owner(i) {}
    T value;
    index owner;
  };

public:
  struct handle {
    std::uint64_t domain;
    index slot_index;
    Generation generation;
  };
  // 显式域参数仅用于重现调用方误配；默认路径从同一 Runtime 取号。
  explicit slot_map(std::pmr::memory_resource* resource = std::pmr::get_default_resource(),
                    std::uint64_t domain = next_domain())
      : domain_(domain), slots_(resource), dense_(resource) {
    if (!domain)
      throw std::invalid_argument("零域编号");
  }
  slot_map(slot_map&& other) noexcept
      : domain_(std::exchange(other.domain_, 0)), free_(std::exchange(other.free_, none)),
        slots_(std::move(other.slots_)), dense_(std::move(other.dense_)) {}
  slot_map& operator=(slot_map&&) = delete;

  template <class... Args> handle emplace(Args&&... args) {
    if (!domain_)
      throw std::logic_error("移动后的空容器");
    const bool append = free_ == none;
    if (append && slots_.size() >= none)
      throw std::length_error("槽索引耗尽");
    const auto i = append ? static_cast<index>(slots_.size()) : free_;
    if (append)
      slots_.emplace_back();
    try {
      dense_.emplace_back(i, std::forward<Args>(args)...);
    } catch (...) {
      if (append)
        slots_.pop_back();
      throw;
    }
    auto& s = slots_[i];
    if (!append)
      free_ = s.next_free;
    s.position = static_cast<index>(dense_.size() - 1);
    return {domain_, i, s.generation};
  }

  T* get(handle h) noexcept {
    if (domain_ == 0 || h.domain != domain_ || h.slot_index >= slots_.size())
      return nullptr;
    const auto& s = slots_[h.slot_index];
    return s.position != none && s.generation == h.generation ? &dense_[s.position].value : nullptr;
  }
  bool erase(handle h) noexcept {
    if (!get(h))
      return false;
    auto& s = slots_[h.slot_index];
    if (s.position != dense_.size() - 1) {
      auto& moved = dense_[s.position];
      moved = std::move(dense_.back());
      slots_[moved.owner].position = s.position;
    }
    dense_.pop_back();
    s.position = none;
    // 已用尽的槽永久退出空闲链，避免旧句柄重新命中。
    if (s.generation != std::numeric_limits<Generation>::max()) {
      ++s.generation;
      s.next_free = free_;
      free_ = h.slot_index;
    }
    return true;
  }
  void clear() noexcept {
    while (!dense_.empty()) {
      const auto i = dense_.back().owner;
      erase({domain_, i, slots_[i].generation});
    }
  }

private:
  std::uint64_t domain_;
  index free_ = none;
  std::pmr::vector<slot> slots_;
  std::pmr::vector<entry> dense_;
};
} // namespace p13
