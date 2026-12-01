// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_OPS_CONTAINER_OPS_H_
#define CAORS_META_OPS_CONTAINER_OPS_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <span>

namespace caors::meta {

using cap::dynamic_sequence_size;
using cap::sequence_ops;

/** @brief 容器只读迭代器的类型擦除操作表。 */
struct container_iterator_ops {
  using create_fn = void* (*)(const void*) noexcept;
  using clone_fn = void* (*)(const void*) noexcept;
  using destroy_fn = void (*)(void*) noexcept;
  using advance_fn = void (*)(void*) noexcept;
  using equal_fn = bool (*)(const void*, const void*) noexcept;

  create_fn begin = nullptr;
  create_fn end = nullptr;
  clone_fn clone = nullptr;
  destroy_fn destroy = nullptr;
  advance_fn advance = nullptr;
  equal_fn equal = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return begin != nullptr && end != nullptr && clone != nullptr && destroy != nullptr &&
           advance != nullptr && equal != nullptr;
  }
};

/** @brief 唯一键容器的完整访问协议。集合的 mapped 地址为空。 */
struct keyed_container_ops {
  using visitor = bool (*)(void*, const void*, const void*);
  bool owns_elements = false;
  bool complete_coverage = false;
  std::size_t (*size)(const void*) = nullptr;
  /** @brief 同步访问；回调返回 false 即停止。迭代期间宿主须保持有效且不能结构修改。 */
  bool (*visit)(const void*, void*, visitor) = nullptr;
  /** @brief 按目标比较器检查候选键，返回首个冲突下标，成功返回键数。 */
  std::size_t (*first_duplicate)(const void*, std::span<void* const>, memory_resource*) = nullptr;
  /** @brief 使用目标分配器和比较器准备完整集合并安装，候选地址仅在调用期间有效。 */
  bool (*replace)(void*, std::span<void* const>, std::span<void* const>) = nullptr;
};

/** @brief 集合容器运行期访问操作表。 */
struct set_ops {
  using get_value_type_fn = type (*)() noexcept;
  using size_fn = std::size_t (*)(const void*) noexcept;
  using clear_fn = void (*)(void*) noexcept;
  using insert_fn = bool (*)(void*, const void*);
  using iterator_value_fn = const void* (*)(const void*) noexcept;

  size_fn size = nullptr;
  clear_fn clear = nullptr;
  insert_fn insert = nullptr;
  container_iterator_ops iterator{};
  iterator_value_fn iterator_value = nullptr;
  get_value_type_fn get_value_type = nullptr;

  const keyed_container_ops* keyed = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return get_value_type != nullptr && size != nullptr && iterator.valid() &&
           iterator_value != nullptr;
  }
};

/** @brief 关联容器运行期访问操作表。 */
struct associative_ops {
  using get_key_type_fn = type (*)() noexcept;
  using get_value_type_fn = type (*)() noexcept;
  using size_fn = std::size_t (*)(const void*) noexcept;
  using clear_fn = void (*)(void*) noexcept;
  using insert_fn = bool (*)(void*, const void*, const void*);
  using iterator_key_fn = const void* (*)(const void*) noexcept;
  using iterator_value_fn = const void* (*)(const void*) noexcept;

  size_fn size = nullptr;
  clear_fn clear = nullptr;
  insert_fn insert = nullptr;
  container_iterator_ops iterator{};
  iterator_key_fn iterator_key = nullptr;
  iterator_value_fn iterator_value = nullptr;
  get_key_type_fn get_key_type = nullptr;
  get_value_type_fn get_value_type = nullptr;

  const keyed_container_ops* keyed = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return get_key_type != nullptr && get_value_type != nullptr && size != nullptr &&
           iterator.valid() && iterator_key != nullptr && iterator_value != nullptr;
  }
};

} // namespace caors::meta

#endif
