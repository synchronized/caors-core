// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/memory/unique_ptr.h"

#include <array>
#include <cstdint>
#include <span>
#include <utility>

namespace caors::background {
/** @brief 应用内操作编号与字节格式版本，均从一开始。 */
struct operation_id {
  std::uint32_t id, version;
  friend bool operator==(operation_id, operation_id) = default;
};

/** @brief 计算入口只在调用期间借用字节，返回已初始化长度或应用错误码。 */
using compute_fn = result<std::size_t, std::uint32_t> (*)(std::span<const std::byte>,
                                                          std::span<std::byte>) noexcept;

namespace detail {
struct owned_access;
struct native_driver;
}

/** @brief 生产端独占的连续载荷，可附带按值保存的小型字节头。 */
class owned_bytes {
public:
  /** @brief 接管分配块。size 为有效长度，capacity 为整块容量，均不含头部。
   * 不得借用输入。释放器须匹配分配方式，允许任意线程调用并保活到结果释放。
   */
  template <std::size_t N = 0>
    requires(N <= 32)
  static owned_bytes adopt(caors::unique_ptr<std::byte> data, std::size_t size,
                           std::size_t capacity,
                           const std::array<std::byte, N>& prefix = {}) noexcept {
    owned_bytes bytes;
    bytes.data_ = std::move(data);
    bytes.size_ = size;
    bytes.capacity_ = capacity;
    bytes.prefix_size_ = N;
    for (std::size_t i = 0; i < N; ++i)
      bytes.prefix_[i] = prefix[i];
    return bytes;
  }

private:
  friend struct detail::native_driver;
  friend struct detail::owned_access;
  owned_bytes() = default;
  caors::unique_ptr<std::byte> data_;
  std::size_t size_{}, capacity_{}, prefix_size_{};
  std::array<std::byte, 32> prefix_{};
};

namespace detail {
// Native 和生成的 Worker 使用同一组边界检查，校验后才构造借用视图。
struct owned_access {
  static bool valid(const owned_bytes& bytes, std::size_t limit) noexcept {
    return bytes.prefix_size_ <= limit && bytes.capacity_ <= limit - bytes.prefix_size_ &&
           bytes.size_ <= bytes.capacity_ && (bytes.data_ || !bytes.capacity_);
  }
  static std::span<const std::byte> prefix(const owned_bytes& bytes) noexcept {
    return {bytes.prefix_.data(), bytes.prefix_size_};
  }
  static std::span<const std::byte> payload(const owned_bytes& bytes) noexcept {
    return {bytes.data_.get(), bytes.size_};
  }
};
}

/** @brief 仅借用输入，返回的头部与载荷容量之和不得超过第二个参数。 */
using owned_compute_fn = result<owned_bytes, std::uint32_t> (*)(std::span<const std::byte>,
                                                                std::size_t) noexcept;

/** @brief 操作的结果存储方式。 */
enum class output_mode { preallocated, owned };

/** @brief 静态操作声明。Native 入口须保活至排空，Web 宿主使用生成的空入口。 */
struct operation {
  operation_id key;
  std::size_t max_input, max_output;
  compute_fn compute;
  owned_compute_fn compute_owned{};
  output_mode mode = output_mode::preallocated;

  /** @brief 声明由操作自行分配并移交结果的入口。 */
  static constexpr operation owned(operation_id key, std::size_t max_input, std::size_t max_output,
                                   owned_compute_fn fn) noexcept {
    return {key, max_input, max_output, nullptr, fn, output_mode::owned};
  }
};
} // namespace caors::background
