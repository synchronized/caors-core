// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"
#include "caors/containers/map.h"
#include "caors/containers/vector.h"

#include <algorithm>
#include <optional>

namespace caors::data {

/** @brief 带稳定 GUID 的有序集合。集合拥有身份和值，重排只移动身份顺序。
 * 插入、重排不会搬迁已有元素。删除元素、清空及替换容器会使相应借用失效。
 * 并发写入和读写需要调用方同步。资源须活过容器及其拥有的对象。
 */
template <typename T> class identified_sequence {
public:
  using value_type = T;
  using allocator_type = memory::allocator<T>;

  explicit identified_sequence(allocator_type alloc = {}) : order_(alloc), values_(alloc) {}
  identified_sequence(const identified_sequence& other)
    requires std::is_copy_constructible_v<T>
      : identified_sequence(other, allocator_type{}) {}
  identified_sequence(const identified_sequence& other, allocator_type alloc)
    requires std::is_copy_constructible_v<T>
      : order_(other.order_, alloc), values_(other.values_, alloc) {}
  identified_sequence(identified_sequence&& other) : identified_sequence(other.get_allocator()) {
    exchange_contents(other);
  }
  identified_sequence(identified_sequence&& other, allocator_type alloc)
    requires(std::is_move_constructible_v<T> || std::is_copy_constructible_v<T>)
      : identified_sequence(alloc) {
    take(other);
  }
  identified_sequence& operator=(const identified_sequence& other)
    requires std::is_copy_constructible_v<T>
  {
    if (this != &other) {
      identified_sequence next(other, get_allocator());
      exchange_contents(next);
    }
    return *this;
  }
  identified_sequence& operator=(identified_sequence&& other)
    requires(std::is_move_constructible_v<T> || std::is_copy_constructible_v<T>)
  {
    if (this != &other) {
      identified_sequence next(std::move(other), get_allocator());
      exchange_contents(next);
    }
    return *this;
  }

  [[nodiscard]] allocator_type get_allocator() const noexcept { return order_.get_allocator(); }
  [[nodiscard]] std::size_t size() const noexcept { return order_.size(); }
  [[nodiscard]] bool empty() const noexcept { return order_.empty(); }
  /** @brief 返回当前位置的身份，越界时返回 nil。 */
  [[nodiscard]] identity::guid identity_at(std::size_t index) const noexcept {
    return index < size() ? order_[index] : identity::guid{};
  }
  /** @brief 查询身份在当前顺序中的下标，缺失时返回空。 */
  [[nodiscard]] std::optional<std::size_t> find_index(identity::guid id) const noexcept {
    auto at = std::ranges::find(order_, id);
    if (at == order_.end())
      return {};
    return static_cast<std::size_t>(at - order_.begin());
  }
  [[nodiscard]] const T* find(identity::guid id) const noexcept {
    auto at = values_.find(id);
    return at == values_.end() ? nullptr : std::addressof(at->second);
  }
  [[nodiscard]] T* find(identity::guid id) noexcept {
    return const_cast<T*>(std::as_const(*this).find(id));
  }
  /** @brief 在目标位置构造新元素；越界、nil 或重复身份返回 false 且不消费参数。 */
  template <typename... Args> bool emplace(std::size_t index, identity::guid id, Args&&... args) {
    if (index > size() || !id)
      return false;
    auto [at, inserted] = values_.try_emplace(id, std::forward<Args>(args)...);
    if (!inserted)
      return false;
    // 两处存储必须同时生效，顺序数组扩容失败时回收刚构造的节点。
    struct rollback {
      decltype(values_)& values;
      decltype(at) entry;
      bool active = true;
      ~rollback() {
        if (active)
          values.erase(entry);
      }
    } guard{values_, at};
    order_.insert(order_.begin() + index, id);
    guard.active = false;
    return true;
  }
  /** @brief 将已有身份移动到最终下标。失效下标或缺失身份返回 false。 */
  bool move(identity::guid id, std::size_t destination) {
    const auto from = find_index(id);
    if (!from || destination >= size())
      return false;
    auto current = order_.begin() + *from;
    auto target = order_.begin() + destination;
    if (current < target)
      std::rotate(current, current + 1, target + 1);
    else if (current > target)
      std::rotate(target, current, current + 1);
    return true;
  }
  /** @brief 按身份删除，缺失身份返回 false。 */
  bool erase(identity::guid id) {
    auto index = find_index(id);
    if (!index)
      return false;
    order_.erase(order_.begin() + *index);
    values_.erase(id);
    return true;
  }
  void clear() noexcept {
    order_.clear();
    values_.clear();
  }

private:
  void exchange_contents(identified_sequence& other) noexcept {
    order_.swap(other.order_);
    values_.swap(other.values_);
  }
  void take(identified_sequence& other) {
    if (get_allocator() == other.get_allocator()) {
      exchange_contents(other);
      return;
    }
    order_.reserve(other.size());
    for (auto id : other.order_) {
      if constexpr (std::is_move_constructible_v<T>)
        emplace(size(), id, std::move(*other.find(id)));
      else
        emplace(size(), id, std::as_const(*other.find(id)));
    }
    other.clear();
  }
  containers::vector<identity::guid> order_;
  containers::map<identity::guid, T> values_;
};
} // namespace caors::data
