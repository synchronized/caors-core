// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/method.h"

namespace caors::meta::detail {

/** @brief `meta::method` 和 `meta::method_set` 的内部构造访问口。 */
class method_access final {
public:
  [[nodiscard]] static method make(const method_record* data, meta::type owner = {}) noexcept {
    return method{data, std::move(owner)};
  }

  [[nodiscard]] static method_set make_set(const method_set_record* data,
                                           meta::type owner = {}) noexcept {
    return method_set{data, std::move(owner)};
  }
};

} // namespace caors::meta::detail
