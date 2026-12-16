// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/method.h"

namespace caors::meta::detail {

/** @brief `meta::method` 和 `meta::overloads` 的内部构造访问口。 */
class method_access final {
public:
  [[nodiscard]] static method make(const method_record* data, meta::type owner = {},
                                   const base_cast_path* path = nullptr) noexcept {
    return method{data, std::move(owner), path};
  }

  [[nodiscard]] static overloads make_overloads(const overloads_record* data, meta::type owner = {},
                                                const base_cast_path* path = nullptr) noexcept {
    return overloads{data, std::move(owner), path};
  }
};

} // namespace caors::meta::detail
