// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry_state.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/error.h"
#include <algorithm>
#include <unordered_map>

#include "caors/meta/detail/type_access.h"

#include <utility>

namespace caors::meta::detail {
namespace {
template <typename Record> auto member_key(const indexed_member<Record>& field) {
  return std::pair{field.host.value(), field.name.view()};
}
template <typename Record>
const indexed_member<Record>* find_member(const containers::vector<indexed_member<Record>>& entries,
                                          type_id host, string_name name) {
  const auto key = std::pair{host.value(), name.view()};
  const auto it = std::ranges::lower_bound(entries, key, {}, member_key<Record>);
  return it != entries.end() && member_key(*it) == key ? &*it : nullptr;
}

auto base_key(const indexed_base& path) {
  return std::pair{path.host.value(), path.base.value()};
}

const indexed_base* find_base_path(std::span<const indexed_base> paths, type_id host, type_id base) {
  const auto key = std::pair{host.value(), base.value()};
  const auto it = std::ranges::lower_bound(paths, key, {}, base_key);
  return it != paths.end() && base_key(*it) == key ? &*it : nullptr;
}

} // namespace

const indexed_base* registry_state::find_base(type_id host, type_id base) const {
  return find_base_path(base_paths, host, base);
}

const indexed_property* registry_state::find_property(type_id host, string_name name) const {
  return find_member(inherited_properties, host, name);
}

const indexed_method* registry_state::find_method(type_id host, string_name name) const {
  return find_member(inherited_methods, host, name);
}

build_diagnostic registry_state::freeze() {
  if (frozen.load(std::memory_order_relaxed))
    return {};
  // 按元素数量构造，允许调试迭代器控制块的分配失败向调用方传播。
  decltype(owned_candidates) index(0, owned_candidates.get_allocator());
  using declarations = cap::detail::owned_candidate_declarations;
  const auto key = type_id_of<declarations>();
  for (const auto& entry : types) {
    const auto& record = entry.second;
    const auto* declared = static_cast<const declarations*>(record->find_capability(key));
    if (declared)
      for (const auto& candidate : declared->entries)
        index.push_back({candidate.owner_key.value(), record.get()});
  }
  std::ranges::sort(index, {}, [](const indexed_owned_candidate& item) {
    return std::pair{item.owner_key, item.actual->id.value()};
  });
  decltype(inherited_properties) fields(0, inherited_properties.get_allocator());
  decltype(inherited_methods) methods(0, inherited_methods.get_allocator());
  decltype(member_casts) casts(0, member_casts.get_allocator());
  decltype(base_paths) paths(0, base_paths.get_allocator());
  // 每个类型只占一个标记，按宿主区分遍历轮次；检查重复路径时无需逐边分配。
  struct visit_mark {
    std::uint64_t id;
    type_id host;
  };
  containers::vector<visit_mark> marks(0, memory::allocator<visit_mark>{resource});
  marks.reserve(types.size());
  for (const auto& entry : types)
    marks.push_back({entry.first, {}});
  std::ranges::sort(marks, {}, &visit_mark::id);
  for (const auto& entry : types) {
    const auto& host = *entry.second;
    if (host.bases().empty())
      continue;
    const auto first = paths.size();
    paths.push_back({{host.id, casts.size(), 0, true}, host.id});
    for (auto i = first; i < paths.size(); ++i) {
      const auto path = paths[i];
      const auto* owner = find_type_data(*this, path.base);
      if (!owner)
        return {registration_errc::missing_parent, host.id, host.name, {}, {}, {}, path.base};
      for (const auto& field : owner->properties())
        fields.push_back({path, field.name, owner, &field});
      for (const auto& group : owner->methods())
        methods.push_back({path, group.name(), owner, &group});
      for (const auto& edge : owner->bases()) {
        auto mark = std::ranges::lower_bound(marks, edge.parent.value(), {}, &visit_mark::id);
        if (mark == marks.end() || mark->id != edge.parent.value())
          return {registration_errc::missing_parent, host.id, host.name, {}, {}, {}, edge.parent};
        if (edge.parent == host.id || mark->host == host.id)
          return {registration_errc::inconsistent_type, host.id, host.name, {}, {}, {}, edge.parent};
        mark->host = host.id;
        // 单链直接延长转换序列；分叉时只复制共享前缀，新路径继续按派生到基类的顺序执行。
        auto start = path.path_start;
        if (start + path.depth != casts.size()) {
          start = casts.size();
          for (std::size_t j = 0; j < path.depth; ++j) {
            const auto step = casts[path.path_start + j];
            casts.push_back(step);
          }
        }
        casts.push_back(edge);
        paths.push_back(
            {{host.id, start, path.depth + 1, path.castable && edge.valid()}, edge.parent});
      }
    }
  }
  std::ranges::sort(paths, {}, base_key);
  std::ranges::sort(fields, {}, member_key<property_data>);
  for (std::size_t i = 1; i < fields.size(); ++i) {
    if (member_key(fields[i - 1]) == member_key(fields[i])) {
      const auto* host = find_type_data(*this, fields[i].host);
      return {registration_errc::duplicate_field, host->id, host->name, fields[i].name};
    }
  }
  // 同名方法由最近的声明隐藏整组基类重载。
  std::ranges::sort(methods, {}, [](const indexed_method& item) {
    return std::pair{member_key(item), item.depth};
  });
  // 仅当声明类型派生自其余声明类型时遮蔽它们；独立分支同名时须从具体基类查询。
  auto out = methods.begin();
  for (auto first = methods.begin(); first != methods.end();) {
    const auto last = std::find_if(first + 1, methods.end(), [&](const auto& item) {
      return member_key(item) != member_key(*first);
    });
    if (std::all_of(first + 1, last, [&](const auto& item) {
          return find_base_path(paths, first->declaring->id, item.declaring->id) != nullptr;
        }))
      *out++ = *first;
    first = last;
  }
  methods.erase(out, methods.end());
  base_paths.swap(paths);
  inherited_methods.swap(methods);
  inherited_properties.swap(fields);
  member_casts.swap(casts);
  owned_candidates.swap(index);
  frozen.store(true, std::memory_order_release);
  return {};
}

type_data* find_type_data(registry_state& state, type_id id) {
  const auto position = state.types.find(id.value());
  if (position == state.types.end()) {
    return nullptr;
  }

  return position->second.get();
}

const type_data* find_type_data(const registry_state& state, type_id id) {
  const auto position = state.types.find(id.value());
  if (position == state.types.end()) {
    return nullptr;
  }

  return position->second.get();
}

namespace {

build_diagnostic validate_representations(const registry_state& state) {
  const auto contract = cap::contract_id<cap::representation>();
  std::unordered_map<const type_data*, bool> complete;
  std::vector<const type_data*> path;
  for (const auto& entry : state.types) {
    const type_data* record = entry.second.get();
    while (record) {
      auto* raw = record->find_capability(contract);
      if (!raw && record->descriptor)
        raw = record->descriptor->find_capability(contract);
      if (!raw)
        break;
      auto [it, added] = complete.try_emplace(record, false);
      if (!added) {
        if (!it->second)
          return {
              registration_errc::inconsistent_type, record->id, record->name, {}, {}, contract};
        break;
      }
      path.push_back(record);
      const auto& binding = *static_cast<const cap::binding<cap::representation>*>(raw);
      if (!cap::representation::validate(binding))
        return {
            registration_errc::invalid_argument, record->id, record->name, {}, {}, contract};
      record = find_type_data(state, binding.data.native_id);
    }
    for (auto* done : path)
      complete[done] = true;
    path.clear();
  }
  return {};
}

} // namespace

build_diagnostic validate_registry(const registry_state& state) {
  for (const auto& [raw_id, stored] : state.types) {
    if (stored == nullptr || !stored->valid() || stored->id.value() != raw_id) {
      return {registration_errc::invalid_type, stored ? stored->id : type_id{},
              stored ? stored->name : string_name{}};
    }

    for (const auto& edge : stored->bases()) {
      if (!state.types.contains(edge.parent.value()))
        return {registration_errc::missing_parent, stored->id, stored->name, {}, {}, {}, edge.parent};
    }

    if (stored->name) {
      const auto name_position = state.names.find(stored->name);
      if (name_position == state.names.end() || name_position->second != stored.get()) {
        return {registration_errc::inconsistent_type, stored->id, stored->name};
      }
    }

    if (stored->guid) {
      const auto guid_position = state.guids.find(stored->guid);
      if (guid_position == state.guids.end() || guid_position->second != stored.get()) {
        return {registration_errc::inconsistent_type, stored->id, stored->name};
      }
    }

    if (!stored->members_valid()) {
      return {registration_errc::invalid_type, stored->id, stored->name};
    }

    for (const auto& nested : stored->nested_types()) {
      if (!nested.valid()) {
        return {registration_errc::invalid_type, stored->id, stored->name};
      }
      if (!state.types.contains(nested.nested_type.value())) {
        return {registration_errc::missing_type,
                stored->id,
                stored->name,
                {},
                {},
                {},
                nested.nested_type};
      }
    }
  }

  for (const auto& [index, stored] : state.cpp_types) {
    (void)index;
    if (stored == nullptr || find_type_data(state, stored->id) != stored) {
      return {registration_errc::inconsistent_type};
    }
  }

  for (const auto& [name, stored] : state.names) {
    if (stored == nullptr || stored->name != name) {
      return {registration_errc::inconsistent_type};
    }
  }

  for (const auto& [guid_value, stored] : state.guids) {
    if (stored == nullptr || stored->guid != guid_value) {
      return {registration_errc::inconsistent_type};
    }
  }

  return validate_representations(state);
}

} // namespace caors::meta::detail
