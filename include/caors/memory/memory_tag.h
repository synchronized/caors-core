// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/memory/memory_resource.h"

#include <cstdint>
#include <string_view>
#include <system_error>

namespace caors::memory {

/** @brief 单一 Runtime 内的分配用途标识。默认构造表示通用堆标签 0。 */
class memory_tag {
public:
  constexpr memory_tag() noexcept = default;
  /** @brief 返回进程内编号，仅用于当前 Runtime。 */
  [[nodiscard]] constexpr std::uint32_t value() const noexcept { return value_; }
  friend constexpr bool operator==(memory_tag, memory_tag) noexcept = default;

private:
  explicit constexpr memory_tag(std::uint32_t value) noexcept : value_(value) {}
  friend CAORS_API result<memory_tag, std::error_code>
  try_register_memory_tag(std::string_view name);
  std::uint32_t value_{};
};

/** @brief 并发统计的逐项采样。字节数只计请求载荷；累计次数达到 UINT64_MAX 后保持该值，表示至少这么多次。 */
struct memory_tag_statistics {
  std::size_t live_bytes;
  std::size_t peak_bytes;
  std::uint64_t allocation_count;
  std::uint64_t deallocation_count;
};

/** @brief 宿主与插件共享的自定义标签数和单名原始字节数上限。默认及两个内建标签另行保留。 */
struct memory_tag_limits {
  std::uint32_t max_entries = 1024;
  std::size_t max_name_bytes = 255;
};

/** @brief 在同一把锁下读取的自定义标签额度、已用数及最长名称字节数。 */
struct memory_tag_table_stats {
  memory_tag_limits limits;
  std::size_t entries;
  std::size_t longest_name_bytes;
};

/** @brief 运行时调整登记额度。低于现有用量或条数超过可用编号数时返回 invalid_argument
 * 并保留原额度。 */
[[nodiscard]] CAORS_API std::error_code set_memory_tag_limits(memory_tag_limits limits);

/** @brief 并发安全地读取宿主和插件共享的登记用量。 */
[[nodiscard]] CAORS_API memory_tag_table_stats memory_tag_table_statistics();

/** @brief 尝试登记。名称过长返回 value_too_large，条数已满返回 no_buffer_space。
 * 可捕获的分配失败返回 not_enough_memory。失败不消耗编号，空名和已有名称始终可取。 */
[[nodiscard]] CAORS_API result<memory_tag, std::error_code>
try_register_memory_tag(std::string_view name);

/** @brief 登记必需标签。超额抛出 system_error，分配失败抛出 bad_alloc；禁用异常时失败终止。 */
[[nodiscard]] CAORS_API memory_tag register_memory_tag(std::string_view name);

/** @brief 借用同一 Runtime 内标签的原始名称字节。标签 0 返回空视图。
 * 查询并发安全，无需分配；视图在该 Runtime 存活期间有效。 */
[[nodiscard]] CAORS_API std::string_view memory_tag_name(memory_tag tag);

/** @brief 获取给定标签的进程寿命 PMR。相同 Runtime 的标签资源可按原大小和对齐相互释放。 */
[[nodiscard]] CAORS_API memory_resource& resource(memory_tag tag);

/** @brief 读取原始分配标签的载荷及计数；经其他标签释放仍计入原标签。 */
[[nodiscard]] CAORS_API memory_tag_statistics statistics(memory_tag tag);

} // namespace caors::memory
