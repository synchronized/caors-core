// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_REGISTRY_STATE_H_
#define CAORS_META_DETAIL_REGISTRY_STATE_H_

#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/detail/module_record.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <typeindex>
#include <utility>

namespace caors::meta::detail {

struct indexed_owned_candidate {
  std::uint64_t owner_key;
  const type_record* actual;
};

class registry_state {
public:
  explicit registry_state(memory::memory_resource* internal_resource = nullptr)
      : resource(internal_resource != nullptr ? internal_resource : &memory::process_resource()),
        registrations(core::vector<registration_fn>::allocator_type{resource}),
        types(core::hash_map<std::uint64_t, memory::unique_ptr<type_record>>::allocator_type{
            resource}),
        modules(decltype(modules)::allocator_type{resource}),
        cpp_types(core::hash_map<std::type_index, type_record*>::allocator_type{resource}),
        names(core::hash_map<base::string_name, type_record*>::allocator_type{resource}),
        guids(core::hash_map<base::guid, type_record*, base::guid_hash>::allocator_type{resource}),
        owned_candidates(core::vector<indexed_owned_candidate>::allocator_type{resource}) {}

  mutable std::mutex mutex;
  memory::memory_resource* resource = nullptr;
  // 发布标记之前完成索引构造；只读查询通过 acquire 观察完整状态。
  std::atomic<bool> frozen{false};
  /** @brief 在持有注册表写锁时构建候选索引；分配失败仍可重试。 */
  void freeze();
  bool registrations_ran = false;
  core::vector<registration_fn> registrations;
  core::hash_map<std::uint64_t, memory::unique_ptr<type_record>> types;
  core::hash_map<base::string_name, module_record> modules;
  core::hash_map<std::type_index, type_record*> cpp_types;
  core::hash_map<base::string_name, type_record*> names;
  core::hash_map<base::guid, type_record*, base::guid_hash> guids;
  core::vector<indexed_owned_candidate> owned_candidates;
};

[[nodiscard]] type_record* find_type_record(registry_state& state, type_id id);
[[nodiscard]] const type_record* find_type_record(const registry_state& state, type_id id);
[[nodiscard]] build_diagnostic validate_registry(const registry_state& state);

template <typename Callback>
decltype(auto) read_registry_state(const registry_state& state, Callback&& callback) {
  if (state.frozen.load(std::memory_order_acquire)) {
    return std::invoke(std::forward<Callback>(callback), state);
  }

  std::lock_guard lock{state.mutex};
  return std::invoke(std::forward<Callback>(callback), state);
}

} // namespace caors::meta::detail

#endif
