// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../index/runtime_index.h"
#include "../module/module_record.h"
#include "caors/containers/unordered_map.h"
#include "caors/containers/vector.h"
#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/registry.h"
#include "type_store.h"

#include <atomic>
#include <functional>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

struct extension_queue;

class registry_state {
public:
  explicit registry_state(caors::memory_resource* internal_resource = nullptr)
      : resource(internal_resource != nullptr ? internal_resource : &caors::default_resource()),
        types(resource), modules(decltype(modules)::allocator_type{resource}), index(resource) {}

  caors::memory_resource* resource = nullptr;
  // 发布标记用于拒绝遗留草稿写入。宿主负责同步移交只读注册代。
  std::atomic<bool> frozen{false};
  /** @brief 构建器单线程生成并发布索引。分配失败仍可重试。 */
  build_diagnostic freeze();
  type_store types;
  caors::unordered_map<caors::string_name, module_record> modules;
  runtime_index index;
};

[[nodiscard]] build_diagnostic publish_registry(registry_state& state, extension_queue* extensions);
[[nodiscard]] build_diagnostic validate_registry(const registry_state& state);

} // namespace caors::meta::detail
