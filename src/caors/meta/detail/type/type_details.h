// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/detail/construction_data.h"
#include "caors/meta/detail/overload_set_data.h"
#include "caors/meta/detail/property_data.h"
#include "caors/meta/detail/type_data.h"

#include <iterator>

namespace caors::meta::detail {

struct type_details {
  // 空区间构造允许调试迭代器分配失败抛出，并兼容没有默认构造函数的签名类型。
  static constexpr std::move_iterator<construction_data*> empty_signatures{};
  explicit type_details(caors::memory_resource* resource)
      : bases(0, caors::allocator<parent_cast_ops>{resource}), annotations(*resource),
        properties(0, caors::allocator<property_data>{resource}),
        methods(0, caors::allocator<overload_set_data>{resource}),
        construction_records(empty_signatures, empty_signatures,
                             caors::allocator<construction_data>{resource}),
        nested_types(0, caors::allocator<nested_type_data>{resource}),
        capabilities(0, caors::allocator<cap::detail::capability_data>{resource}) {}

  caors::vector<parent_cast_ops> bases;
  metadata_set annotations;
  caors::vector<property_data> properties{};
  caors::vector<overload_set_data> methods{};
  caors::vector<construction_data> construction_records;
  caors::vector<nested_type_data> nested_types{};
  caors::vector<cap::detail::capability_data> capabilities{};
};

} // namespace caors::meta::detail
