// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_CONTRACT_H_
#define CAORS_META_CAP_SEQUENCE_CONTRACT_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

#include <limits>
#include <span>

namespace caors::meta::cap {
inline constexpr std::size_t dynamic_sequence_size = std::numeric_limits<std::size_t>::max();
/** @brief 顺序容器运行期访问操作表。 */
struct sequence_ops {
  using get_value_type_fn = type (*)() noexcept;
  using size_fn = std::size_t (*)(const void*) noexcept;
  using const_element_fn = const void* (*)(const void*, std::size_t) noexcept;
  using mutable_element_fn = void* (*)(void*, std::size_t) noexcept;
  using clear_fn = void (*)(void*) noexcept;
  using resize_fn = bool (*)(void*, std::size_t, memory::memory_resource*);
  using append_fn = bool (*)(void*, const void*);

  size_fn size = nullptr;
  const_element_fn element = nullptr;
  mutable_element_fn mutable_element = nullptr;
  clear_fn clear = nullptr;
  resize_fn resize = nullptr;
  append_fn append = nullptr;
  bool can_read = true;
  bool read_in_place = false;
  get_value_type_fn get_value_type = nullptr;
  std::size_t fixed_size = dynamic_sequence_size;
  bool owns_elements = false;
  bool complete_coverage = false;
  /** @brief 用同类型的独占元素候选完整恢复集合；分配器由目标保留。 */
  bool (*replace_elements)(void*, std::span<void* const>) = nullptr;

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

  using visit_fn = bool (*)(void*, const void*);
  /** @brief 可选的顺序遍历。与按下标访问的顺序和值一致，回调返回 false 时立即停止。 */
  bool (*walk_elements)(const sequence_ops&, const void*, std::size_t, void*, visit_fn) = nullptr;

  /** @brief 通过同一个入口访问真实元素或临时代理值。回调不得保存元素地址。 */
  template <typename Visit>
  [[nodiscard]] bool visit_element(const void* host, std::size_t index, Visit&& visit) const {
    if (!host)
      return false;
    if (read_proxy) {
      auto invoke = [&](const void* value) { visit(value); };
      return read_proxy(host, index, &invoke, [](void* context, const void* value) {
        (*static_cast<decltype(invoke)*>(context))(value);
      });
    }
    const auto* value = element ? element(host, index) : nullptr;
    if (!value)
      return false;
    visit(value);
    return true;
  }

  /** @brief 按顺序借用元素。count 为调用前取得的长度，回调期间不得改变宿主结构。 */
  template <typename Visit>
  [[nodiscard]] bool visit_elements(const void* host, std::size_t count, Visit&& visit) const {
    if (!host)
      return false;
    auto invoke = [&](const void* value) { return visit(value); };
    return (walk_elements ? walk_elements : &visit_by_index)(
        *this, host, count, &invoke, [](void* context, const void* value) {
          return (*static_cast<decltype(invoke)*>(context))(value);
        });
  }

  /** @brief 使用当前绑定的下标映射遍历，兼容显式覆盖的元素和代理读取操作。 */
  static bool visit_by_index(const sequence_ops& ops, const void* host, std::size_t count,
                             void* context, visit_fn visit) {
    for (std::size_t i = 0; i < count; ++i) {
      bool keep_going = false;
      if (!ops.visit_element(host, i,
                             [&](const void* value) { keep_going = visit(context, value); }) ||
          !keep_going)
        return false;
    }
    return true;
  }

  [[nodiscard]] bool valid() const noexcept {
    return size && (fixed_size == dynamic_sequence_size || (!insert && !erase)) &&
           (element ? !read_proxy && !write_proxy : read_proxy && !mutable_element);
  }
};

struct sequence_data {
  /** @brief 在宿主所属的注册代解析元素描述。 */
  meta::type (*element_type)(const meta::type&) noexcept = nullptr;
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
    return b.ops.valid() && b.data.element_type;
  }
};

} // namespace caors::meta::cap

#endif
