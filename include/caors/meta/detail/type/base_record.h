// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"
#include "caors/meta/detail/type/base_cast_ops.h"

namespace caors::meta::detail {

/** @brief 一条直接基类声明。仅按 ID 登记时，两种转换入口均为空。 */
struct base_record {
  type_id base{};
  base_cast_ops cast{};

  [[nodiscard]] constexpr bool valid() const noexcept {
    return base && ((!cast.const_upcast && !cast.mutable_upcast) || cast.valid());
  }

  [[nodiscard]] constexpr bool castable() const noexcept { return base && cast.valid(); }
};

} // namespace caors::meta::detail
