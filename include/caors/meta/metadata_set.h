// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/containers.h"
#include "caors/base/string_name.h"
#include "caors/base/type_id.h"
#include "caors/core/erased_storage.h"
#include "caors/meta/error.h"

#include <type_traits>
#include <utility>

namespace caors::core {
class value;
}

namespace caors::meta {
namespace detail {
class type_record;
struct extension_entry;
struct metadata_entry {
  base::type_id id;
  core::erased_storage payload;
};
} // namespace detail

/** @brief 单个登记目标拥有的类型化元数据。每个归一化原生类型只能登记一次。 */
class metadata_set {
public:
  metadata_set() = default;
  /** @brief 借用指定资源来存储条目和堆载荷，资源须活过这些分配。 */
  explicit metadata_set(base::memory_resource& resource)
      // MSVC 调试迭代器会在空向量构造时分配代理。使用可报告分配失败的计数构造。
      : entries_(0, base::allocator<detail::metadata_entry>{resource}) {}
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
    entries_.push_back({runtime_type_of<value_type>(), std::move(payload)});
    return {};
  }

  /** @brief 按名称借用元数据值。没有命名表或键时返回空指针，借用要求所属集合有效。 */
  [[nodiscard]] CAORS_API const core::value* find(base::string_name key) const noexcept;

  /** @brief 在构建期间查询可写注解，后续插入可能使借用失效。 */
  template <typename T> [[nodiscard]] std::remove_cvref_t<T>* find_mutable() noexcept {
    return const_cast<std::remove_cvref_t<T>*>(std::as_const(*this).template find<T>());
  }
  /** @brief 查询借用的注解，缺失时返回空指针。冻结后的借用要求注册代存活。 */
  template <typename T> [[nodiscard]] const std::remove_cvref_t<T>* find() const noexcept {
    const auto id = runtime_type_of<T>();
    for (const auto& entry : entries_)
      if (entry.id == id)
        return static_cast<const std::remove_cvref_t<T>*>(entry.payload.data());
    return nullptr;
  }

private:
  friend class detail::type_record;
  friend struct detail::extension_entry;
  base::vector<detail::metadata_entry> entries_;
};
namespace detail {
[[nodiscard]] inline const metadata_set& empty_metadata_set() noexcept {
  static const metadata_set empty;
  return empty;
}
} // namespace detail
} // namespace caors::meta
