// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../index/runtime_index.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/registry.h"
#include "module_store.h"
#include "type_store.h"

#include <atomic>

namespace caors::meta::detail {

struct extension_queue;

class registry_state final {
public:
  explicit registry_state(caors::memory_resource* internal_resource = nullptr)
      : resource(internal_resource != nullptr ? internal_resource : &caors::default_resource()),
        types(resource), modules(resource), index(resource) {}

  caors::memory_resource* resource;
  type_store types;
  module_store modules;
  runtime_index index;

  [[nodiscard]] bool frozen() const noexcept { return frozen_.load(std::memory_order_acquire); }
  /** @brief 构建器单线程整理模块并发布索引。失败后可继续登记和重试。 */
  [[nodiscard]] build_diagnostic freeze();

private:
  // 发布标记用于拒绝遗留草稿写入。宿主负责同步移交只读注册代。
  std::atomic<bool> frozen_{false};
};

[[nodiscard]] build_diagnostic publish_registry(registry_state& state, extension_queue* extensions);
[[nodiscard]] build_diagnostic validate_registry(const registry_state& state);

} // namespace caors::meta::detail
