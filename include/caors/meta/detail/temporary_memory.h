// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/arena/arena_resource.h"

#include <optional>

namespace caors::meta::detail {

/** @brief 为一次 meta 操作解析临时资源，并在Arena 上建立自动回滚作用域。 */
class temporary_memory_scope final {
public:
  explicit temporary_memory_scope(memory::memory_resource* resource)
      : resource_(resource != nullptr ? resource : &memory::thread_scratch()) {
    if (auto* arena = dynamic_cast<memory::arena_resource*>(resource_); arena != nullptr) {
      arena_scope_.emplace(*arena);
    }
  }

  temporary_memory_scope(const temporary_memory_scope&) = delete;
  temporary_memory_scope& operator=(const temporary_memory_scope&) = delete;

  [[nodiscard]] memory::memory_resource* resource() const noexcept { return resource_; }

private:
  memory::memory_resource* resource_ = nullptr;
  std::optional<memory::arena_scope> arena_scope_{};
};

} // namespace caors::meta::detail
