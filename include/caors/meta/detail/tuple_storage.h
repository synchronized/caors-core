// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_TUPLE_STORAGE_H_
#define CAORS_META_DETAIL_TUPLE_STORAGE_H_

#include "caors/core/containers.h"
#include "caors/meta/type.h"

namespace caors::meta::detail {

/** @brief tuple-like 单个元素运行期访问操作表。 */
struct tuple_element_storage {
  using get_value_type_fn = type (*)(const type& owner) noexcept;
  using const_element_fn = const void* (*)(const void*) noexcept;
  using mutable_element_fn = void* (*)(void*) noexcept;

  const_element_fn element = nullptr;
  mutable_element_fn mutable_element = nullptr;
  get_value_type_fn get_value_type = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return get_value_type != nullptr && element != nullptr;
  }
};

/** @brief tuple-like 运行期访问操作表。 */
struct tuple_storage {
  vector<tuple_element_storage> elements{};

  [[nodiscard]] bool valid() const noexcept {
    for (const tuple_element_storage& element : elements) {
      if (!element.valid()) {
        return false;
      }
    }

    return true;
  }
};

} // namespace caors::meta::detail

#endif
