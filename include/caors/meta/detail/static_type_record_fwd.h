// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/type_id.h"

#include <type_traits>

namespace caors::meta::detail {

class type_record;

template <typename T> [[nodiscard]] const type_record* static_type_record_ptr_of() noexcept;
template <typename T> [[nodiscard]] type_id static_type_id() noexcept {
  return runtime_type_of<std::remove_cv_t<std::remove_reference_t<T>>>();
}

} // namespace caors::meta::detail
