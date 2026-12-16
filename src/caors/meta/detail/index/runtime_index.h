// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/build_diagnostic.h"
#include "caors/meta/detail/type/base_cast_ops.h"
#include "caors/meta/detail/type/type_record.h"

namespace caors::meta::detail {

class type_store;

struct indexed_owned_candidate {
  std::uint64_t owner_key;
  const type_record* actual;
};

// 从宿主到目标基类的转换路径。offset 是 base_casts 中的起始下标，depth 是继承层数。
struct base_cast_path {
  type_id host;
  std::size_t offset;
  std::size_t depth;
};

struct indexed_base : base_cast_path {
  type_id base;
};

template <typename Record> struct indexed_member : base_cast_path {
  string_name name;
  const type_record* declaring;
  const Record* member;
};

using indexed_property = indexed_member<property_record>;
using indexed_method = indexed_member<overloads_record>;

class runtime_index final {
public:
  // 枚举顺序借用本索引的条目，禁止浅拷贝。
  runtime_index(const runtime_index&) = delete;
  runtime_index& operator=(const runtime_index&) = delete;
  explicit runtime_index(memory_resource* resource)
      : owned_candidates(caors::allocator<indexed_owned_candidate>{resource}),
        properties(caors::allocator<indexed_property>{resource}),
        methods(caors::allocator<indexed_method>{resource}),
        property_order(caors::allocator<const indexed_property*>{resource}),
        method_order(caors::allocator<const indexed_method*>{resource}),
        bases(caors::allocator<indexed_base>{resource}),
        base_casts(caors::allocator<base_cast_ops>{resource}) {}

  [[nodiscard]] std::span<const indexed_property* const>
  visible_properties(type_id host) const noexcept;
  [[nodiscard]] std::span<const indexed_method* const> visible_methods(type_id host) const noexcept;
  const indexed_base* find_base(type_id host, type_id base) const;
  const indexed_property* find_property(type_id host, string_name name) const;
  const indexed_method* find_overloads(type_id host, string_name name) const;
  template <typename T> T* upcast(const base_cast_path& path, T* address) const {
    for (const auto& edge : std::span{base_casts}.subspan(path.offset, path.depth)) {
      if constexpr (std::is_const_v<T>)
        address = edge.upcast_const(address);
      else
        address = edge.upcast(address);
      if (!address)
        break;
    }
    return address;
  }
  [[nodiscard]] std::span<const indexed_owned_candidate> candidates() const noexcept {
    return owned_candidates;
  }

private:
  friend build_diagnostic build_index(runtime_index&, const type_store&, memory_resource*);
  caors::vector<indexed_owned_candidate> owned_candidates;
  caors::vector<indexed_property> properties;
  caors::vector<indexed_method> methods;
  caors::vector<const indexed_property*> property_order;
  caors::vector<const indexed_method*> method_order;
  caors::vector<indexed_base> bases;
  caors::vector<base_cast_ops> base_casts;
};

} // namespace caors::meta::detail
