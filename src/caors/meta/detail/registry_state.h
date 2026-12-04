// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/unordered_map.h"
#include "caors/base/vector.h"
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

struct member_path {
  type_id host;
  std::size_t path_start;
  std::size_t depth;
  bool castable;
};

template <typename Record> struct indexed_member : member_path {
  string_name name;
  const type_record* declaring;
  const Record* member;
};

using indexed_property = indexed_member<property_record>;
using indexed_method = indexed_member<method_set_record>;

class registry_state {
public:
  explicit registry_state(memory::memory_resource* internal_resource = nullptr)
      : resource(internal_resource != nullptr ? internal_resource : &memory::process_resource()),
        registrations(base::vector<registration_fn>::allocator_type{resource}),
        types(base::unordered_map<std::uint64_t, memory::unique_ptr<type_record>>::allocator_type{
            resource}),
        modules(decltype(modules)::allocator_type{resource}),
        cpp_types(base::unordered_map<std::type_index, type_record*>::allocator_type{resource}),
        names(base::unordered_map<base::string_name, type_record*>::allocator_type{resource}),
        guids(base::unordered_map<base::guid, type_record*, base::guid_hash>::allocator_type{resource}),
        owned_candidates(base::vector<indexed_owned_candidate>::allocator_type{resource}) {}

  mutable std::mutex mutex;
  memory::memory_resource* resource = nullptr;
  // 发布标记之前完成索引构造；只读查询通过 acquire 观察完整状态。
  std::atomic<bool> frozen{false};
  /** @brief 在持有注册表写锁时构建候选索引；分配失败仍可重试。 */
  build_diagnostic freeze();
  const indexed_property* find_property(type_id host, string_name name) const;
  const indexed_method* find_method(type_id host, string_name name) const;
  std::span<const parent_cast_ops> cast_path(const member_path& field) const noexcept {
    return std::span{member_casts}.subspan(field.path_start, field.depth);
  }
  bool registrations_ran = false;
  base::vector<registration_fn> registrations;
  base::unordered_map<std::uint64_t, memory::unique_ptr<type_record>> types;
  base::unordered_map<base::string_name, module_record> modules;
  base::unordered_map<std::type_index, type_record*> cpp_types;
  base::unordered_map<base::string_name, type_record*> names;
  base::unordered_map<base::guid, type_record*, base::guid_hash> guids;
  base::vector<indexed_owned_candidate> owned_candidates;
  base::vector<indexed_property> inherited_properties{base::allocator<indexed_property>{resource}};
  base::vector<indexed_method> inherited_methods{base::allocator<indexed_method>{resource}};
  base::vector<parent_cast_ops> member_casts{base::allocator<parent_cast_ops>{resource}};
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
