// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_OPS_MODEL_H_
#define CAORS_META_DETAIL_BUILTIN_OPS_MODEL_H_

#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/cap/scalar/std.h"
#include "caors/meta/detail/builtin/keyed_storage_model.h"
#include "caors/meta/detail/builtin/sequence_storage_model.h"
#include "caors/meta/detail/builtin/wrapper_storage_model.h"

#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/optional/std.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/wrapper/traits.h"

#include <type_traits>
#include <variant>

namespace caors::meta::detail {

template <typename T> [[nodiscard]] builtin_ops builtin_ops_of() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  if constexpr (std::is_pointer_v<type>) {
    return wrapper_storage_of<type>();
  } else if constexpr (cap::sequence_traits<type>::enabled) {
    return sequence_storage_of<type>();
  } else if constexpr (has_keyed_storage<type>) {
    return &standard_keyed_storage<type>();
  } else if constexpr (cap::wrapper_traits<type>::is_wrapper &&
                       !cap::optional_traits<type>::enabled) {
    return wrapper_storage_of<type>();
  } else {
    return std::monostate{};
  }
}

} // namespace caors::meta::detail

#endif
