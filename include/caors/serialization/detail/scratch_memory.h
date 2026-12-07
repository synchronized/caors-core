// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/arena/arena_resource.h"

#include <optional>

namespace caors::serialization::detail {

/**
 * @brief 为一次内部操作解析 scratch 资源，并在 memory::arena_resource 上建立自动回滚作用域。
 *
 * 普通 memory_resource 仍依赖容器逐项释放；使用 Arena 时由作用域析构回滚。
 */
class scratch_memory_scope final {
public:
  explicit scratch_memory_scope(memory::memory_resource* resource)
      : resource_(resource != nullptr ? resource : &memory::thread_scratch()) {
    if (auto* arena = dynamic_cast<memory::arena_resource*>(resource_); arena != nullptr) {
      arena_scope_.emplace(*arena);
    }
  }

  scratch_memory_scope(const scratch_memory_scope&) = delete;
  scratch_memory_scope& operator=(const scratch_memory_scope&) = delete;

  /** @brief 返回解析后的 scratch 资源。 */
  [[nodiscard]] memory::memory_resource* resource() const noexcept { return resource_; }

private:
  memory::memory_resource* resource_ = nullptr;
  std::optional<memory::arena_scope> arena_scope_{};
};

} // namespace caors::serialization::detail
