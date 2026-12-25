// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/byte_buffer.h"
#include "caors/memory/unique_ptr.h"

namespace caors::background {
namespace detail {
struct work;
struct native_driver;
struct web_driver;
}

/** @brief 独占结果，可活过服务。移动或销毁后旧视图失效。 */
class output {
public:
  output(output&&) noexcept = default;
  output& operator=(output&& other) noexcept {
    if (this != &other) {
      data_ = std::move(other.data_);
      owned_ = std::move(other.owned_);
      size_ = other.size_;
      charge_ = std::move(other.charge_);
    }
    return *this;
  }
  /** @brief 借用已初始化的输出区间。 */
  std::span<const std::byte> view() const noexcept {
    return owned_ ? std::span<const std::byte>{owned_.get(), size_} : data_.view();
  }

private:
  friend class service;
  friend struct detail::work;
  friend struct detail::native_driver;
  friend struct detail::web_driver;
  output() = default;
  memory_budget::reservation charge_;
  byte_buffer data_;
  caors::unique_ptr<std::byte> owned_;
  std::size_t size_{};
};
} // namespace caors::background
