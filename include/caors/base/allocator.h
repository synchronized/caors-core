// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_ALLOCATOR_H_
#define CAORS_BASE_ALLOCATOR_H_

#include "caors/base/memory_resource.h"

#include <memory>
#include <type_traits>
#include <utility>

namespace caors::base {

/**
 * @brief 借用标准 PMR 资源的容器分配器。资源须活过容器及其分配的存储。
 *
 * 普通复制构造容器时选择库的固定资源。容器赋值保留目标资源，交换要求两端资源等价。
 * 并发分配与释放能力由底层资源决定。
 */
template <typename T> class allocator {
public:
  using value_type = T;
  using is_always_equal = std::false_type;

  /** @brief 使用共享 Runtime 的固定默认资源。 */
  allocator() noexcept : allocator(default_resource()) {}
  /** @brief 借用调用方指定的资源。 */
  explicit allocator(std::pmr::memory_resource& resource) noexcept : resource_(&resource) {}
  /** @brief 转换元素类型时保留原资源。 */
  template <typename U>
  allocator(const allocator<U>& other) noexcept : resource_(other.resource()) {}

  /** @brief 分配 count 个元素的原始存储，溢出或资源不足时按标准 PMR 语义失败。 */
  [[nodiscard]] T* allocate(std::size_t count) {
    return std::pmr::polymorphic_allocator<T>{resource_}.allocate(count);
  }

  /** @brief 归还由等价资源分配的存储，count 必须匹配原始请求。 */
  void deallocate(T* ptr, std::size_t count) noexcept {
    std::pmr::polymorphic_allocator<T>{resource_}.deallocate(ptr, count);
  }

  /** @brief 构造元素，并向参与 uses_allocator 协议的嵌套对象和 pair 成员传递资源。 */
  template <typename U, typename... Args> void construct(U* ptr, Args&&... args) {
    std::uninitialized_construct_using_allocator(ptr, *this, std::forward<Args>(args)...);
  }

  /** @brief 返回独立复制容器时使用的分配器。 */
  [[nodiscard]] allocator select_on_container_copy_construction() const noexcept { return {}; }
  /** @brief 返回借用的非空资源。 */
  [[nodiscard]] std::pmr::memory_resource* resource() const noexcept { return resource_; }

  /** @brief 判断两个分配器是否可相互归还存储。 */
  template <typename U> bool operator==(const allocator<U>& other) const noexcept {
    return *resource_ == *other.resource();
  }

private:
  std::pmr::memory_resource* resource_;
};

} // namespace caors::base

#endif
