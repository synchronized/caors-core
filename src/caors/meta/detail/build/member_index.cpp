// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../index/keys.h"
#include "../method/overloads_record.h"
#include "../registry/type_store.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/error.h"

#include <algorithm>
#include <utility>

namespace caors::meta::detail {
build_diagnostic build_index(runtime_index& output, const type_store& types,
                             memory_resource* resource) {
  // 按元素数量构造，允许调试迭代器控制块的分配失败向调用方传播。
  decltype(output.owned_candidates) index(0, output.owned_candidates.get_allocator());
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
  decltype(output.inherited_properties) fields(0, output.inherited_properties.get_allocator());
  decltype(output.inherited_methods) methods(0, output.inherited_methods.get_allocator());
  decltype(output.member_casts) casts(0, output.member_casts.get_allocator());
  decltype(output.base_paths) paths(0, output.base_paths.get_allocator());
  // 每个类型只占一个标记，按宿主区分遍历轮次；检查重复路径时无需逐边分配。
  struct visit_mark {
    std::uint64_t id;
    type_id host;
  };
  caors::vector<visit_mark> marks(0, caors::allocator<visit_mark>{resource});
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
      const auto* owner = types.find(path.base);
      if (!owner)
        return {registration_errc::missing_base, host.id, host.name, {}, {}, {}, path.base};
      for (const auto& field : owner->properties())
        fields.push_back({path, field.name, owner, &field});
      for (const auto& group : owner->overloads())
        methods.push_back({path, group.name(), owner, &group});
      for (const auto& edge : owner->bases()) {
        auto mark = std::ranges::lower_bound(marks, edge.base.value(), {}, &visit_mark::id);
        if (mark == marks.end() || mark->id != edge.base.value())
          return {registration_errc::missing_base, host.id, host.name, {}, {}, {}, edge.base};
        if (edge.base == host.id || mark->host == host.id)
          return {registration_errc::inconsistent_type, host.id, host.name, {}, {}, {}, edge.base};
        mark->host = host.id;
        // 逻辑继承保留身份和深度，后续原生边也无法恢复整条路径的地址转换能力。
        if (!path.castable || !edge.castable()) {
          paths.push_back({{host.id, 0, path.depth + 1, false}, edge.base});
          continue;
        }
        // 单链直接延长转换序列；分叉时只复制共享前缀，新路径继续按派生到基类的顺序执行。
        auto start = path.path_start;
        if (start + path.depth != casts.size()) {
          start = casts.size();
          for (std::size_t j = 0; j < path.depth; ++j) {
            const auto step = casts[path.path_start + j];
            casts.push_back(step);
          }
        }
        casts.push_back(edge.cast);
        paths.push_back({{host.id, start, path.depth + 1, true}, edge.base});
      }
    }
  }
  std::ranges::sort(paths, {}, base_key);
  std::ranges::sort(fields, {}, member_key<property_record>);
  for (std::size_t i = 1; i < fields.size(); ++i) {
    if (member_key(fields[i - 1]) == member_key(fields[i])) {
      const auto* host = types.find(fields[i].host);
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
  output.base_paths.swap(paths);
  output.inherited_methods.swap(methods);
  output.inherited_properties.swap(fields);
  output.member_casts.swap(casts);
  output.owned_candidates.swap(index);
  return {};
}

} // namespace caors::meta::detail
