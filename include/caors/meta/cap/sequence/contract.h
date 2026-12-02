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

  [[nodiscard]] bool valid() const noexcept { return size != nullptr && element != nullptr; }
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
