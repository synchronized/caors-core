// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/method.h"

namespace caors::meta::detail {

/** @brief `meta::method` 和 `meta::overload_set` 的内部构造访问口。 */
class method_access final {
public:
  [[nodiscard]] static method make(const method_record* data, meta::type owner = {},
                                   const member_path* path = nullptr) noexcept {
    return method{data, std::move(owner), path};
  }

  [[nodiscard]] static overload_set make_set(const overload_set_record* data, meta::type owner = {},
                                           const member_path* path = nullptr) noexcept {
    return overload_set{data, std::move(owner), path};
  }
};

} // namespace caors::meta::detail
