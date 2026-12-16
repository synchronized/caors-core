// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/property.h"

namespace caors::meta::detail {

/** @brief `meta::property` 的内部构造访问口。 */
class property_access final {
public:
  [[nodiscard]] static property make(const property_record* data, meta::type owner,
                                     const base_cast_path* path = nullptr) noexcept {
    return property{data, owner, path};
  }
};

} // namespace caors::meta::detail
