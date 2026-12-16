// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/capability_storage.h"

#include "caors/containers/vector.h"
#include "caors/meta/detail/construction/construction_record.h"
#include "../method/method_store.h"
#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/detail/type/type_record.h"

#include <iterator>

namespace caors::meta::detail {

struct type_details {
  // 仅在草稿写入或扩展应用时创建。默认记录没有注册代资源。
  [[nodiscard]] static type_details& ensure(type_record& record);
  // 空区间构造允许调试迭代器分配失败抛出，并兼容没有默认构造函数的签名类型。
  static constexpr std::move_iterator<construction_record*> empty_signatures{};
  explicit type_details(caors::memory_resource* resource)
      : bases(0, caors::allocator<parent_cast_ops>{resource}), metadata(*resource),
        properties(0, caors::allocator<property_record>{resource}),
        construction_records(empty_signatures, empty_signatures,
                             caors::allocator<construction_record>{resource}),
        nested_types(0, caors::allocator<nested_type_record>{resource}),
        capabilities(0, caors::allocator<cap::detail::capability_data>{resource}) {}

  caors::vector<parent_cast_ops> bases;
  metadata_set metadata;
  caors::vector<property_record> properties{};
  caors::unique_ptr<method_store> methods{};
  caors::vector<construction_record> construction_records;
  caors::vector<nested_type_record> nested_types{};
  caors::vector<cap::detail::capability_data> capabilities{};
};

} // namespace caors::meta::detail
