// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_TUPLE_CONTRACT_H_
#define CAORS_META_CAP_TUPLE_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include <span>

namespace caors::meta::cap {
/** @brief 单个固定位置的原生类型和地址访问。只读位置可以省略可写回调。 */
struct tuple_element_ops {
  meta::type (*type)(const meta::type&) noexcept {};
  const void* (*element)(const void*) noexcept {};
  void* (*mutable_element)(void*) noexcept {};
};
/** @brief 按下标排列的固定操作表，元素描述的存储须活过绑定。空表代表零元组。 */
struct tuple_ops {
  std::span<const tuple_element_ops> elements{};
};
namespace detail {
template <typename T> struct native_tuple_traits;
}
class tuple_facade;
template <access> class tuple_view;
/** @brief 固定元数的异质位置协议。元素类型在宿主所属注册代内解析。 */
struct tuple {
  template <typename T> using traits_type = detail::native_tuple_traits<T>;
  using ops_type = tuple_ops;
  using facade_type = tuple_facade;
  template <access A> using view_type = tuple_view<A>;
  static bool validate(const capability_binding<tuple>& b) noexcept {
    for (const auto& slot : b.ops.elements)
      if (!slot.type || !slot.element)
        return false;
    return true;
  }
};
} // namespace caors::meta::cap

#endif
