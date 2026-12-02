// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_OPS_MODEL_H_
#define CAORS_META_DETAIL_BUILTIN_OPS_MODEL_H_

#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/detail/builtin/associative_ops_model.h"
#include "caors/meta/detail/builtin/enum_ops_model.h"
#include "caors/meta/detail/builtin/indirect_ops_model.h"
#include "caors/meta/detail/builtin/pair_ops_model.h"
#include "caors/meta/cap/scalar/model.h"
#include "caors/meta/cap/scalar/std.h"
#include "caors/meta/detail/builtin/set_ops_model.h"
#include "caors/meta/detail/builtin/tuple_ops_model.h"
#include "caors/meta/detail/builtin/variant_ops_model.h"

#include "caors/meta/cap/map/traits.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/traits.h"
#include "caors/meta/cap/variant/traits.h"
#include "caors/meta/cap/wrapper/traits.h"

#include <type_traits>
#include <variant>

namespace caors::meta::detail {

template <typename T> [[nodiscard]] builtin_ops builtin_ops_of() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  if constexpr (std::is_pointer_v<type>) {
    return indirect_ops_ptr_of<type>();
  } else if constexpr (cap::sequence_traits<type>::enabled) {
    return &cap::detail::intrinsic_binding<cap::sequence, cap::sequence_traits<type>>().ops;
  } else if constexpr (cap::set_traits<type>::is_set) {
    return set_ops_ptr_of<type>();
  } else if constexpr (cap::map_traits<type>::is_associative) {
    return associative_ops_ptr_of<type>();
  } else if constexpr (cap::pair_traits<type>::is_pair) {
    return pair_ops_ptr_of<type>();
  } else if constexpr (cap::tuple_traits<type>::is_tuple) {
    return tuple_ops_ptr_of<type>();
  } else if constexpr (cap::variant_traits<type>::is_variant) {
    return variant_ops_ptr_of<type>();
  } else if constexpr (cap::wrapper_traits<type>::is_wrapper) {
    return indirect_ops_ptr_of<type>();
  } else if constexpr (std::is_enum_v<type>) {
    return enum_ops_ptr_of<type>();
  } else if constexpr (cap::scalar_traits<type>::enabled) {
    return &cap::detail::intrinsic_binding<cap::scalar, cap::scalar_traits<type>>().ops;
  } else {
    return std::monostate{};
  }
}

} // namespace caors::meta::detail

#endif
