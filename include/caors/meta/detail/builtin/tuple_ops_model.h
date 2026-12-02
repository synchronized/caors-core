// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_TUPLE_OPS_MODEL_H_
#define CAORS_META_DETAIL_BUILTIN_TUPLE_OPS_MODEL_H_

#include "caors/core/containers.h"
#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/tuple/traits.h"
#include "caors/meta/detail/builtin/ops.h"
#include "caors/meta/detail/tuple_storage.h"

#include <cstddef>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename Tuple, std::size_t Index> struct tuple_element_ops_model {
  using type = std::remove_cv_t<std::remove_reference_t<Tuple>>;
  using element_type = typename cap::tuple_traits<type>::template element_type<Index>;

  [[nodiscard]] static const void* element(const void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::tuple_traits<type>::template element<Index>(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static void* mutable_element(void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::tuple_traits<type>::template mutable_element<Index>(*static_cast<type*>(storage));
  }

  inline static const tuple_element_storage value{
      &element,
      &mutable_element,
      &cap::detail::related_type<element_type>,
  };
};

template <typename T> struct tuple_ops_model {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  template <std::size_t... Indices>
  [[nodiscard]] static tuple_storage make(std::index_sequence<Indices...>) {
    tuple_storage data{};
    data.elements.reserve(sizeof...(Indices));
    (data.elements.push_back(tuple_element_ops_model<type, Indices>::value), ...);
    return data;
  }

  inline static const tuple_storage value =
      make(std::make_index_sequence<cap::tuple_traits<type>::size>{});
};

template <typename T> [[nodiscard]] const tuple_storage* tuple_ops_ptr_of() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (cap::tuple_traits<type>::is_tuple) {
    return tuple_ops_model<type>::value.valid() ? &tuple_ops_model<type>::value : nullptr;
  } else {
    return nullptr;
  }
}

} // namespace caors::meta::detail

#endif
