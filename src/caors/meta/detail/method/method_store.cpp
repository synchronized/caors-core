// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "method_store.h"

#include "caors/meta/error.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

result<method_index> method_store::add(method_record method) {
  if (!method.valid())
    return unexpected{error{registration_errc::invalid_field}};
  if (records_.size() >= std::numeric_limits<std::uint32_t>::max())
    return unexpected{error{registration_errc::invalid_argument}};

  auto group = std::ranges::find(groups_, method.name, &overloads_record::name);
  const auto index = static_cast<std::size_t>(group - groups_.begin());
  const auto pos = static_cast<std::uint32_t>(records_.size());
  std::uint32_t tail = 0;
  const bool fresh = group == groups_.end();
  if (!fresh) {
    tail = group->first_;
    for (std::uint32_t i = 0; i < group->count_; ++i) {
      if (records_[tail].same_signature(method))
        return unexpected{error{registration_errc::duplicate_method}};
      if (i + 1 < group->count_)
        tail = next_.empty() ? tail + 1 : next_[tail];
    }
  }

  // 所有可能失败的扩容都先于逻辑写入。代理用组号和组内序号，扩容后仍有效。
  const bool link = !next_.empty() || (!fresh && tail + 1 != pos);
  if (fresh && groups_.size() == groups_.capacity())
    groups_.reserve(std::max<std::size_t>(2, groups_.size() * 2));
  if (link && next_.capacity() <= pos)
    next_.reserve(static_cast<std::size_t>(pos) + pos / 2 + 1);
  // 小集合先精确增长，避免三个方法的常见布局在提交时再次收缩。
  if (records_.capacity() == pos)
    records_.reserve(pos < 4 ? records_.size() + 1 : records_.size() * 2);
  records_.push_back(std::move(method));
  if (link && next_.empty()) {
    next_.resize(pos);
    std::iota(next_.begin(), next_.end(), 1u);
  }
  if (link)
    next_.push_back(0);
  if (fresh) {
    auto& added = groups_.emplace_back();
    added.name_ = records_.back().name;
    added.first_ = pos;
    added.count_ = 1;
    return method_index{index, 0};
  }
  if (link)
    next_[tail] = pos;
  return method_index{index, group->count_++};
}

method_record& method_store::at(method_index position) {
  const auto& group = groups_.at(position.group);
  if (next_.empty())
    return records_.at(group.first_ + position.overload);
  auto i = group.first_;
  for (std::size_t n = 0; n < position.overload; ++n)
    i = next_.at(i);
  return records_.at(i);
}

bool method_store::valid() const noexcept {
  return std::ranges::all_of(records_, &method_record::valid);
}

void method_store::finish() {
  if (groups_.capacity() > 2)
    groups_.shrink_to_fit();
  if (next_.empty()) {
    records_.shrink_to_fit();
  } else {
    // 所有分配先于下标改写，失败时草稿和代理仍可重试。
    // MSVC 调试迭代器会分配代理。用零长度构造让分配失败可传播，避免仅传分配器的 noexcept 重载。
    caors::vector<std::uint32_t> empty_links(0, next_.get_allocator());
    const bool compact = records_.size() < records_.capacity();
    caors::vector<method_record> ordered(0, records_.get_allocator());
    if (compact)
      ordered.reserve(records_.size());

    std::uint32_t dest = 0;
    for (auto& group : groups_) {
      auto i = group.first_;
      group.first_ = dest;
      for (std::uint32_t n = 0; n < group.count_; ++n) {
        // 需要收缩时直接按最终顺序搬入新空间，避免先收缩再重排。
        if (compact)
          ordered.push_back(std::move(records_[i]));
        i = std::exchange(next_[i], dest++);
      }
    }
    if (compact) {
      records_.swap(ordered);
    } else {
      // 容量恰好时，临时链已转成“原下标 → 目标下标”，逐环归位即可。
      static_assert(std::is_nothrow_swappable_v<method_record>);
      for (std::size_t i = 0; i < next_.size(); ++i) {
        while (next_[i] != i) {
          const auto target = next_[i];
          std::swap(records_[i], records_[target]);
          std::swap(next_[i], next_[target]);
        }
      }
    }
    next_.swap(empty_links);
  }
  for (auto& group : groups_)
    group.data_ = records_.data() + group.first_;
}

} // namespace caors::meta::detail
