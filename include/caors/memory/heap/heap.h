// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/heap/memory_tag.h"

#include <memory>
#include <type_traits>
#include <utility>

namespace caors::memory {

/** @brief 在固定堆上分配原始存储。对齐须为二的幂，零字节也返回可释放的指针。失败抛出 bad_alloc。 */
[[nodiscard]] CAORS_API void* heap_allocate(std::size_t bytes,
                                            std::size_t alignment = alignof(std::max_align_t),
                                            memory_tag tag = {});
/** @brief 归还同一 Runtime 普通堆分配的指针，可跨线程调用。空指针无操作。 */
CAORS_API void heap_deallocate(void* ptr) noexcept;

/** @brief 在指定标签下构造单个对象，构造抛出时归还存储。成功后由调用方通过 heap_destroy 释放。 */
template <typename T, typename... Args>
[[nodiscard]] T* heap_create(memory_tag tag, Args&&... args) {
  std::unique_ptr<void, decltype(&heap_deallocate)> storage{
      heap_allocate(sizeof(T), alignof(T), tag), &heap_deallocate};
  auto* object = std::construct_at(static_cast<T*>(storage.get()), std::forward<Args>(args)...);
  (void)storage.release();
  return object;
}

/** @brief 析构 heap_create 创建的完整对象并归还存储。传入原始类型的指针，空指针无操作。 */
template <typename T> void heap_destroy(T* object) noexcept(std::is_nothrow_destructible_v<T>) {
  if (object) {
    std::unique_ptr<void, decltype(&heap_deallocate)> storage{
        const_cast<std::remove_cv_t<T>*>(object), &heap_deallocate};
    std::destroy_at(object);
  }
}

} // namespace caors::memory
