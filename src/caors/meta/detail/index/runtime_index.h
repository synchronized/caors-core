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

struct member_path {
  type_id host;
  std::size_t path_start;
  std::size_t depth;
  bool castable;
};

struct indexed_base : member_path {
  type_id base;
};

template <typename Record> struct indexed_member : member_path {
  string_name name;
  const type_record* declaring;
  const Record* member;
};

using indexed_property = indexed_member<property_record>;
using indexed_method = indexed_member<overloads_record>;

class runtime_index final {
public:
  explicit runtime_index(memory_resource* resource)
      : owned_candidates(caors::allocator<indexed_owned_candidate>{resource}),
        inherited_properties(caors::allocator<indexed_property>{resource}),
        inherited_methods(caors::allocator<indexed_method>{resource}),
        base_paths(caors::allocator<indexed_base>{resource}),
        member_casts(caors::allocator<base_cast_ops>{resource}) {}

  const indexed_base* find_base(type_id host, type_id base) const;
  const indexed_property* find_property(type_id host, string_name name) const;
  const indexed_method* find_overloads(type_id host, string_name name) const;
  template <typename T> T* upcast(const member_path& path, T* address) const {
    if (!path.castable)
      return nullptr;
    for (const auto& edge : std::span{member_casts}.subspan(path.path_start, path.depth)) {
      if constexpr (std::is_const_v<T>)
        address = edge.const_upcast(address);
      else
        address = edge.mutable_upcast(address);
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
  caors::vector<indexed_property> inherited_properties;
  caors::vector<indexed_method> inherited_methods;
  caors::vector<indexed_base> base_paths;
  caors::vector<base_cast_ops> member_casts;
};

} // namespace caors::meta::detail
