// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_CONTRACT_H_
#define CAORS_META_CAP_SEQUENCE_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

#include <cstddef>
#include <limits>
#include <span>

namespace caors::meta::cap {
inline constexpr std::size_t dynamic_sequence_size = std::numeric_limits<std::size_t>::max();
struct sequence;
/** @brief 批量访问选中的逻辑元素。walk 可提前终止；replace 安装同类型的候选元素。 */
struct sequence_bulk_ops {
  using visitor = bool (*)(void*, const void*);
  bool (*walk)(const void*, void*, visitor) = nullptr;
  bool (*replace)(void*, std::span<void* const>) = nullptr;
};
/** @brief 顺序容器运行期访问操作表。 */
struct sequence_ops {
  bool operator==(const sequence_ops&) const = default;
  using size_fn = std::size_t (*)(const void*) noexcept;
  using const_element_fn = const void* (*)(const void*, std::size_t) noexcept;
  using mutable_element_fn = void* (*)(void*, std::size_t) noexcept;
  size_fn size = nullptr;
  const_element_fn element = nullptr;
  mutable_element_fn mutable_element = nullptr;
  using element_visitor = void (*)(void*, const void*);
  /** @brief 同步读取无地址的代理值。下标有效时调用一次 visitor，传入的地址仅在回调期间有效。 */
  bool (*read_proxy)(const void*, std::size_t, void*, element_visitor) = nullptr;
  /** @brief 把同类型的源值写入代理位置。失效下标或拒绝写入时返回 false。 */
  bool (*write_proxy)(void*, std::size_t, const void*) = nullptr;

  /** @brief 在下标前插入候选，允许 index == size。调用方预检类型、边界和身份协议。 */
  bool (*insert)(void*, std::size_t, void*) = nullptr;
  /** @brief 删除存在的元素。 */
  bool (*erase)(void*, std::size_t) = nullptr;
  /** @brief 将元素移动到最终下标，其余元素的相对顺序保持不变。 */
  bool (*move)(void*, std::size_t, std::size_t) = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return size && (element ? !read_proxy && !write_proxy : read_proxy && !mutable_element);
  }
};

/** @brief 同一绑定的元素类型、定长和所有权信息。 */
struct sequence_data {
  /** @brief 在宿主所属的注册代解析元素描述。 */
  meta::type (*element_type)(const meta::type&) noexcept = nullptr;
  std::size_t fixed_extent = dynamic_sequence_size;
  bool owns_elements = false;
  bool complete_coverage = false;
  /** @brief 返回与当前元素映射一致的批量操作；空表示逐元素访问。 */
  const sequence_bulk_ops* (*select_bulk)(const capability_binding<sequence>&) = nullptr;
  bool operator==(const sequence_data&) const = default;
};
template <typename T> struct sequence_traits;
class sequence_facade;
template <access> class sequence_view;
/** @brief 顺序容器协议。实例操作绑定宿主，元素信息可由 Facade 查询。 */
struct sequence {
  template <typename T> using traits_type = sequence_traits<T>;
  using ops_type = sequence_ops;
  using data_type = sequence_data;
  using facade_type = sequence_facade;
  template <access A> using view_type = sequence_view<A>;
  static bool validate(const capability_binding<sequence>& b) noexcept {
    return b.ops.valid() && b.data.element_type &&
           (b.data.fixed_extent == dynamic_sequence_size || (!b.ops.insert && !b.ops.erase));
  }
};

} // namespace caors::meta::cap

#endif
