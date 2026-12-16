// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"
#include "caors/meta/detail/type/base_cast_ops.h"

namespace caors::meta::detail {

/** @brief 直接基类声明必须同时提供只读和可写的地址转换。 */
struct base_record {
  type_id base{};
  base_cast_ops cast{};

  [[nodiscard]] constexpr bool valid() const noexcept { return base && cast.valid(); }
};

} // namespace caors::meta::detail
