// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_SHA256_H_
#define CAORS_BASE_SHA256_H_

#include "caors/base/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace caors::base {

/** @brief SHA-256 标准顺序的 32 字节摘要，可直接持久化或比较。 */
using sha256_digest = std::array<std::byte, 32>;

/** @brief 分块计算字节流的 SHA-256。对象拥有全部状态，可复制，无需动态分配。 */
class CAORS_API sha256_hasher {
public:
  /** @brief 初始化为空消息。 */
  sha256_hasher() noexcept;
  /** @brief 追加原始字节。累计长度超过 2^61−1 字节时返回 invalid_argument，保留原状态。 */
  [[nodiscard]] error update(std::span<const std::byte> bytes) noexcept;
  /** @brief 返回当前内容的摘要，可重复调用，此后仍可追加数据。 */
  [[nodiscard]] sha256_digest digest() const noexcept;

private:
  std::array<std::uint32_t, 8> state_;
  std::array<std::byte, 64> tail_{};
  std::uint64_t byte_count_{};
};

/** @brief 一次计算整段字节的 SHA-256，输入长度约束同 update()。 */
[[nodiscard]] CAORS_API result<sha256_digest> sha256(std::span<const std::byte> bytes) noexcept;

} // namespace caors::base

#endif
