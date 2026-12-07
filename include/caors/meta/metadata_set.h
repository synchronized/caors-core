// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/type_id.h"
#include "caors/containers/vector.h"
#include "caors/core/erased_storage.h"
#include "caors/meta/error.h"

#include <type_traits>
#include <utility>

namespace caors::meta {
namespace detail {
struct type_data;
struct extension_entry;
struct metadata_entry {
  identity::type_id id;
  core::erased_storage payload;
};
} // namespace detail

/** @brief 单个登记目标拥有的类型化元数据。每个归一化原生类型只能登记一次。 */
class metadata_set {
public:
  metadata_set() = default;
  /** @brief 借用指定资源来存储条目和堆载荷，资源须活过这些分配。 */
  explicit metadata_set(memory::memory_resource& resource)
      // MSVC 调试迭代器会在空向量构造时分配代理。使用可报告分配失败的计数构造。
      : entries_(0, memory::allocator<detail::metadata_entry>{resource}) {}
  metadata_set(const metadata_set&) = delete;
  metadata_set& operator=(const metadata_set&) = delete;
  metadata_set(metadata_set&&) noexcept = default;
  metadata_set& operator=(metadata_set&&) = default;

  /** @brief 原位构造注解，支持不可移动的载荷。重复类型返回错误并保留原值。 */
  template <typename T, typename... Args> error emplace(Args&&... args) {
    using value_type = std::remove_cvref_t<T>;
    if (find<value_type>())
      return registration_errc::duplicate_component;
    core::erased_storage payload{*entries_.get_allocator().resource()};
    payload.emplace<value_type>(std::forward<Args>(args)...);
    entries_.push_back({type_id_of<value_type>(), std::move(payload)});
    return {};
  }

  /** @brief 在构建期间查询可写注解，后续插入可能使借用失效。 */
  template <typename T> [[nodiscard]] std::remove_cvref_t<T>* find_mutable() noexcept {
    return const_cast<std::remove_cvref_t<T>*>(std::as_const(*this).template find<T>());
  }
  /** @brief 查询借用的注解，缺失时返回空指针。冻结后的借用要求注册代存活。 */
  template <typename T> [[nodiscard]] const std::remove_cvref_t<T>* find() const noexcept {
    const auto id = type_id_of<T>();
    for (const auto& entry : entries_)
      if (entry.id == id)
        return static_cast<const std::remove_cvref_t<T>*>(entry.payload.data());
    return nullptr;
  }

private:
  friend struct detail::type_data;
  friend struct detail::extension_entry;
  containers::vector<detail::metadata_entry> entries_;
};
namespace detail {
// 类型注解可通过 ADL 在类型擦除前记录目标相关信息，其他注解无需实现此操作。
template <typename Owner, typename M>
concept target_bound_metadata = requires(M& value) {
  { bind_metadata_target(std::type_identity<Owner>{}, value) } noexcept;
};

template <typename Owner, typename M, typename... A>
error emplace_type_metadata(metadata_set& set, A&&... args) {
  auto status = set.template emplace<M>(std::forward<A>(args)...);
  if constexpr (target_bound_metadata<Owner, std::remove_cvref_t<M>>) {
    if (!status)
      bind_metadata_target(std::type_identity<Owner>{}, *set.template find_mutable<M>());
  }
  return status;
}

[[nodiscard]] inline const metadata_set& empty_metadata_set() noexcept {
  static const metadata_set empty;
  return empty;
}
} // namespace detail
} // namespace caors::meta
