// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace caors {

/** @brief 累计次数和字节数各自在 UINT64_MAX 饱和，当前及峰值用量按地址空间大小计。 */
struct memory_statistics {
  std::uint64_t allocation_count = 0;
  std::uint64_t deallocation_count = 0;
  std::uint64_t bytes_allocated = 0;
  std::uint64_t bytes_deallocated = 0;
  std::size_t bytes_in_use = 0;
  std::size_t peak_bytes_in_use = 0;
};

class CAORS_API tracking_resource final : public memory_resource {
public:
  explicit tracking_resource(memory_resource* upstream = nullptr) noexcept;

  [[nodiscard]] memory_resource* upstream_resource() const noexcept;
  /** @brief 独立原子读数，并发采样不保证多个字段来自同一时刻。 */
  [[nodiscard]] memory_statistics statistics() const noexcept;
  /** @brief 在分配和归还静止时清空累计项，保留在用字节并以它作为新峰值基线。 */
  void reset_statistics() noexcept;

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override;
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) noexcept override;
  bool do_is_equal(const memory_resource& other) const noexcept override;

  memory_resource* upstream_ = nullptr;
  std::atomic<std::uint64_t> allocation_count_{0};
  std::atomic<std::uint64_t> deallocation_count_{0};
  std::atomic<std::uint64_t> bytes_allocated_{0};
  std::atomic<std::uint64_t> bytes_deallocated_{0};
  std::atomic<std::size_t> bytes_in_use_{0};
  std::atomic<std::size_t> peak_bytes_in_use_{0};
};

} // namespace caors
