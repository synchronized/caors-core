// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_INDEXED_EDIT_H_
#define CAORS_META_CAP_SEQUENCE_INDEXED_EDIT_H_

#include "caors/meta/detail/native_type_ops_model.h"

#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace caors::meta::cap::detail {
// 随机访问序列共用最终下标语义。View 在进入这些操作前检查下标。
template <typename Container> struct indexed_reorder {
  using element = typename Container::value_type;

  static bool move(Container& c, std::size_t from, std::size_t to)
    requires(!std::is_const_v<std::remove_reference_t<typename Container::reference>> &&
             std::is_move_constructible_v<element> && meta::detail::meta_move_assignable<element>())
  {
    if (from == to)
      return true;
    using difference = typename Container::difference_type;
    auto source = c.begin() + static_cast<difference>(from);
    auto dest = c.begin() + static_cast<difference>(to);
    // 显式保存元素值，兼容位代理，并避免交换分配器不等的嵌套容器。
    element saved(std::move(*source));
    if (from < to)
      std::move(source + 1, dest + 1, source);
    else
      std::move_backward(dest, source, source + 1);
    *dest = std::move(saved);
    return true;
  }
};

template <typename Container> struct indexed_edit : indexed_reorder<Container> {
  using element = typename Container::value_type;

  static bool insert(Container& c, std::size_t index, element& value)
    requires(std::is_move_constructible_v<element> && meta::detail::meta_move_assignable<element>())
  {
    c.emplace(c.begin() + static_cast<typename Container::difference_type>(index),
              std::move(value));
    return true;
  }
  static bool erase(Container& c, std::size_t index)
    requires(meta::detail::meta_move_assignable<element>())
  {
    c.erase(c.begin() + static_cast<typename Container::difference_type>(index));
    return true;
  }
};
} // namespace caors::meta::cap::detail

#endif
