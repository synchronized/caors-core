// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_PAIR_OPS_MODEL_H_
#define CAORS_META_DETAIL_BUILTIN_PAIR_OPS_MODEL_H_

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/detail/builtin/ops.h"
#include "caors/meta/detail/pair_storage.h"

#include <type_traits>

namespace caors::meta::detail {

template <typename T> struct pair_ops_model {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  using first_type = typename cap::pair_traits<type>::first_type;
  using second_type = typename cap::pair_traits<type>::second_type;

  [[nodiscard]] static const void* first(const void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::pair_traits<type>::first(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static void* mutable_first(void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::pair_traits<type>::mutable_first(*static_cast<type*>(storage));
  }

  [[nodiscard]] static const void* second(const void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::pair_traits<type>::second(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static void* mutable_second(void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::pair_traits<type>::mutable_second(*static_cast<type*>(storage));
  }

  [[nodiscard]] static pair_storage make() {
    pair_storage result{
        &first,
        &mutable_first,
        &second,
        &mutable_second,
    };

    result.get_key_type = &cap::detail::related_type<first_type>;
    result.get_value_type = &cap::detail::related_type<second_type>;
    return result;
  }

  inline static const pair_storage value = make();
};

template <typename T> [[nodiscard]] const pair_storage* pair_ops_ptr_of() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (cap::pair_traits<type>::is_pair) {
    return pair_ops_model<type>::value.valid() ? &pair_ops_model<type>::value : nullptr;
  } else {
    return nullptr;
  }
}

} // namespace caors::meta::detail

#endif
