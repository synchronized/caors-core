// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/module_record.h"
#include "caors/meta/module.h"

namespace caors::meta::detail {

/** @brief `meta::module` 的内部访问口。 */
class module_access final {
public:
  [[nodiscard]] static module make(const registry* registry, const module_record* data) noexcept {
    return module{registry, data};
  }

  [[nodiscard]] static const module_record* data_of(const module& view) noexcept {
    return view.data_ != nullptr && view.data_->valid() ? view.data_ : nullptr;
  }
};

} // namespace caors::meta::detail
