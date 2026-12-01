// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_MEMORY_RESOURCE_H_
#define CAORS_BASE_MEMORY_RESOURCE_H_

#include "caors/export.h"

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <string_view>

namespace caors::base {

/** @brief CAORS 资源接口，与标准 PMR 是同一类型。资源由调用方管理寿命。 */
using memory_resource = std::pmr::memory_resource;

/** @brief 单一 Runtime 内的分配用途标识。默认构造表示通用堆标签 0。 */
class memory_tag {
public:
  constexpr memory_tag() noexcept = default;
  /** @brief 返回进程内编号，仅用于当前 Runtime。 */
  [[nodiscard]] constexpr std::uint32_t value() const noexcept { return value_; }
  friend constexpr bool operator==(memory_tag, memory_tag) noexcept = default;

private:
  explicit constexpr memory_tag(std::uint32_t value) noexcept : value_(value) {}
  friend CAORS_API memory_tag register_memory_tag(std::string_view name);
  std::uint32_t value_{};
};

/** @brief 并发统计的逐项采样；字节数只包含调用方请求的载荷。 */
struct memory_tag_statistics {
  std::size_t live_bytes;
  std::size_t peak_bytes;
  std::size_t allocation_count;
  std::size_t deallocation_count;
};

/** @brief 按文本登记进程寿命的标签。重复名称返回同一编号，空文本返回标签 0。登记可能分配内存。 */
[[nodiscard]] CAORS_API memory_tag register_memory_tag(std::string_view name);

/** @brief 获取给定标签的进程寿命 PMR。相同 Runtime 的标签资源可按原大小和对齐相互释放。 */
[[nodiscard]] CAORS_API memory_resource& resource(memory_tag tag);

/** @brief 读取原始分配标签的载荷及计数；经其他标签释放仍计入原标签。 */
[[nodiscard]] CAORS_API memory_tag_statistics statistics(memory_tag tag);

/** @brief 返回共享 Runtime 的固定默认 PMR 资源。支持并发分配，地址在 Runtime 存活期间稳定。 */
[[nodiscard]] CAORS_API memory_resource& default_resource() noexcept;

} // namespace caors::base

namespace caors {
using base::memory_resource;
} // namespace caors

namespace caors::memory {
using base::memory_resource;
} // namespace caors::memory

#endif
