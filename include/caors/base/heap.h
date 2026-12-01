// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_HEAP_H_
#define CAORS_BASE_HEAP_H_

#include "caors/base/memory_resource.h"

#include <memory>
#include <type_traits>
#include <utility>

namespace caors::base {

/** @brief 在固定堆上分配原始存储。对齐须为二的幂，零字节也返回可释放的指针。失败抛出 bad_alloc。 */
[[nodiscard]] CAORS_API void*
allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t), memory_tag tag = {});
/** @brief 归还同一 Runtime 普通堆分配的指针，可跨线程调用。空指针无操作。 */
CAORS_API void deallocate(void* ptr) noexcept;

/** @brief 在指定标签下构造单个对象，构造抛出时归还存储。成功后由调用方通过 destroy 释放。 */
template <typename T, typename... Args> [[nodiscard]] T* create(memory_tag tag, Args&&... args) {
  std::unique_ptr<void, decltype(&deallocate)> storage{allocate(sizeof(T), alignof(T), tag),
                                                       &deallocate};
  auto* object = std::construct_at(static_cast<T*>(storage.get()), std::forward<Args>(args)...);
  (void)storage.release();
  return object;
}

/** @brief 析构 create 创建的完整对象并归还存储。传入原始类型的指针，空指针无操作。 */
template <typename T> void destroy(T* object) noexcept(std::is_nothrow_destructible_v<T>) {
  if (object) {
    std::unique_ptr<void, decltype(&deallocate)> storage{const_cast<std::remove_cv_t<T>*>(object),
                                                         &deallocate};
    std::destroy_at(object);
  }
}

} // namespace caors::base

#endif
