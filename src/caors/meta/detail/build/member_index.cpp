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
  decltype(output.properties) fields(0, output.properties.get_allocator());
  decltype(output.methods) methods(0, output.methods.get_allocator());
  decltype(output.base_casts) casts(0, output.base_casts.get_allocator());
  decltype(output.bases) paths(0, output.bases.get_allocator());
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
    paths.push_back({{host.id, casts.size(), 0}, host.id});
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
        // 单链直接延长转换序列；分叉时只复制共享前缀，新路径继续按派生到基类的顺序执行。
        auto offset = path.offset;
        if (offset + path.depth != casts.size()) {
          offset = casts.size();
          for (std::size_t j = 0; j < path.depth; ++j) {
            const auto step = casts[path.offset + j];
            casts.push_back(step);
          }
        }
        casts.push_back(edge.cast);
        paths.push_back({{host.id, offset, path.depth + 1}, edge.base});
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
  // 名称索引用于二分查找。记录位置固定后，按基类登记顺序后序遍历，
  // 只保存查找可见的条目指针，避免为每个类型单独分配或复制转换路径。
  decltype(output.property_order) property_order(0, output.property_order.get_allocator());
  decltype(output.method_order) method_order(0, output.method_order.get_allocator());
  property_order.reserve(fields.size());
  method_order.reserve(methods.size());
  struct frame {
    const type_record* owner;
    std::size_t next;
  };
  caors::vector<frame> stack(0, caors::allocator<frame>{resource});
  for (const auto& path : paths) {
    if (path.depth != 0)
      continue;
    stack.push_back({types.find(path.host), 0});
    while (!stack.empty()) {
      auto& current = stack.back();
      const auto* owner = current.owner;
      const auto bases = owner->bases();
      if (current.next < bases.size()) {
        const auto base = bases[current.next++].base;
        stack.push_back({types.find(base), 0});
        continue;
      }
      for (const auto& field : owner->properties())
        property_order.push_back(find_member(fields, path.host, field.name));
      for (const auto& group : owner->overloads()) {
        const auto* visible = find_member(methods, path.host, group.name());
        if (visible && visible->member == &group)
          method_order.push_back(visible);
      }
      stack.pop_back();
    }
  }
  output.property_order.swap(property_order);
  output.method_order.swap(method_order);
  output.bases.swap(paths);
  output.methods.swap(methods);
  output.properties.swap(fields);
  output.base_casts.swap(casts);
  output.owned_candidates.swap(index);
  return {};
}

} // namespace caors::meta::detail
