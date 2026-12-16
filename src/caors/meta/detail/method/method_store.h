// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/containers/vector.h"
#include "caors/meta/detail/type/member_indices.h"
#include "overload_set_record.h"

namespace caors::meta::detail {

/** @brief 一个类型或模块的全部方法。登记阶段仅向代理交付稳定的逻辑位置。 */
class method_store final {
public:
  explicit method_store(memory_resource* resource)
      : groups_(0, caors::allocator<overload_set_record>{resource}),
        records_(0, caors::allocator<method_record>{resource}),
        next_(0, caors::allocator<std::uint32_t>{resource}) {}

  [[nodiscard]] result<method_index> add(method_record method);
  [[nodiscard]] method_record& at(method_index position);
  [[nodiscard]] bool valid() const noexcept;
  void finish();
  [[nodiscard]] std::span<const overload_set_record> groups() const noexcept { return groups_; }

private:
  caors::vector<overload_set_record> groups_;
  caors::vector<method_record> records_;
  // 仅交错登记同名重载时建立，整理成连续区间后释放。
  caors::vector<std::uint32_t> next_;
};

} // namespace caors::meta::detail
