// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_STATIC_TYPE_RECORD_MODEL_H_
#define CAORS_META_DETAIL_STATIC_TYPE_RECORD_MODEL_H_

#include "caors/meta/cap/associative/model.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/enumeration/model.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/optional/model.h"
#include "caors/meta/cap/owned_object/model.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/sequence_identity/model.h"
#include "caors/meta/cap/set/model.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/model.h"
#include "caors/meta/cap/variant/model.h"
#include "caors/meta/cap/variant/traits.h"
#include "caors/meta/cap/wrapper/traits.h"
#include "caors/meta/detail/builtin_ops_model.h"
#include "caors/meta/detail/static_type_name.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/detail/value_ops_model.h"
#include "caors/meta/type_semantics.h"
#include <algorithm>
#include <array>

#include <type_traits>

namespace caors::meta::detail {

template <typename T> [[nodiscard]] const type_record* static_type_record_ptr_of() noexcept;

template <typename T> [[nodiscard]] type_relation static_type_relation() noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  return type_relation{static_type_id<type>(), static_type_record_ptr_of<type>()};
}

template <typename T> [[nodiscard]] type_semantics static_type_semantics() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  type_semantics result{};

  if constexpr (std::is_pointer_v<type>) {
    using value_type = std::remove_cv_t<std::remove_pointer_t<type>>;

    result.kind = type_kind::raw_pointer;
    result.wrapper = meta::wrapper_semantics::inline_value;
    result.value_type = static_type_relation<value_type>();
    result.indirect = true;
    result.nullable = true;
  } else if constexpr (cap::sequence_traits<type>::enabled) {
    result.kind = type_kind::sequence;
    result.value_type = static_type_relation<typename cap::sequence_traits<type>::element_type>();
  } else if constexpr (cap::set_traits<type>::is_set) {
    result.kind = type_kind::set;
    result.value_type = static_type_relation<typename cap::set_traits<type>::element_type>();
  } else if constexpr (cap::associative_traits<type>::is_associative) {
    result.kind = type_kind::associative;
    result.key_type = static_type_relation<typename cap::associative_traits<type>::key_type>();
    result.value_type = static_type_relation<typename cap::associative_traits<type>::mapped_type>();
  } else if constexpr (cap::pair_traits<type>::is_pair) {
    result.kind = type_kind::pair;
    result.key_type = static_type_relation<typename cap::pair_traits<type>::first_type>();
    result.value_type = static_type_relation<typename cap::pair_traits<type>::second_type>();
  } else if constexpr (cap::tuple_traits<type>::is_tuple) {
    result.kind = type_kind::tuple;
  } else if constexpr (cap::variant_traits<type>::is_variant) {
    result.kind = type_kind::variant;
  } else if constexpr (cap::wrapper_traits<type>::is_wrapper) {
    using wrapped_type = typename cap::wrapper_traits<type>::wrapped_type;
    using value_type = std::remove_cv_t<wrapped_type>;

    result.kind = type_kind::wrapper;
    result.wrapper = cap::wrapper_traits<type>::semantics;
    result.value_type = static_type_relation<value_type>();
    result.indirect = true;
    result.nullable = cap::wrapper_traits<type>::nullable;
  } else {
    if constexpr (std::is_enum_v<type>) {
      result.kind = type_kind::enumeration;
    } else {
      result.kind = type_kind::value;
    }
  }

  return result;
}

template <typename C, typename T>
using intrinsic_model = cap::capability_model<C, typename C::template traits_type<T>>;
template <typename C, typename T>
inline constexpr bool has_intrinsic_model = requires { intrinsic_model<C, T>::make(); };

template <typename T, typename... Contracts> const auto& intrinsic_entries() {
  constexpr auto legacy = meta::capabilities::static_capabilities_size<T>();
  static_assert(!cap::sequence_identity_traits<T>::enabled || cap::sequence_traits<T>::enabled);
  static const auto entries = [] {
    std::array<capability_entry, (legacy + ... + has_intrinsic_model<Contracts, T>)> out{};
    if constexpr (legacy)
      std::copy_n(meta::capabilities::static_capabilities_data<T>(), legacy, out.begin());
    std::size_t index = legacy;
    auto add = [&]<typename C>() {
      if constexpr (has_intrinsic_model<C, T>)
        out[index++] = {cap::contract_id<C>(),
                        &cap::detail::intrinsic_binding<C, typename C::template traits_type<T>>()};
    };
    (add.template operator()<Contracts>(), ...);
    return out;
  }();
  return entries;
}

template <typename T> [[nodiscard]] type_record make_static_type_record() {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  const meta::value_storage_ops value{
      meta::type_layout{sizeof(type), alignof(type)},
      meta::value_ops{
          default_construct_fn_of<type>(),
          value_clone_fn_of<type>(),
          value_resource_clone_fn_of<type>(),
          value_destroy_fn_of<type>(),
          value_assign_fn_of<type>(),
          resource_default_construct_fn_of<type>(),
          resource_destroy_fn_of<type>(),
          value_move_assign_fn_of<type>(),
      },
      meta::value_traits{
          std::is_trivially_copyable_v<type>,
          std::is_trivially_destructible_v<type>,
          std::is_trivially_default_constructible_v<type>,
      },
  };
  const auto& entries =
      intrinsic_entries<type, cap::scalar, cap::enumeration, cap::sequence, cap::sequence_identity,
                        cap::associative, cap::set, cap::tuple, cap::optional, cap::variant,
                        cap::owned_object>();
  return type_record{
      static_type_id<type>(),
      static_type_name<type>(),
      core::declared_type_guid<type>(),
      value,
      static_type_semantics<type>(),
      builtin_ops_of<type>(),
      entries.data(),
      entries.size(),
      false,
  };
}

template <typename T> [[nodiscard]] const type_record* static_type_record_ptr_of() noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  static const type_record data = make_static_type_record<type>();
  return &data;
}

} // namespace caors::meta::detail

#endif
