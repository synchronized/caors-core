// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_STATIC_TYPE_RECORD_MODEL_H_
#define CAORS_META_DETAIL_STATIC_TYPE_RECORD_MODEL_H_

#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/cap/map/model.h"
#include "caors/meta/cap/map/traits.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/sequence_identity/model.h"
#include "caors/meta/cap/set/model.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/tuple/traits.h"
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
  } else if constexpr (cap::map_traits<type>::is_associative) {
    result.kind = type_kind::associative;
    result.key_type = static_type_relation<typename cap::map_traits<type>::key_type>();
    result.value_type = static_type_relation<typename cap::map_traits<type>::mapped_type>();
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

template <typename T> const auto& intrinsic_entries() {
  constexpr auto legacy = meta::capabilities::static_capabilities_size<T>();
  constexpr bool sequence = cap::sequence_traits<T>::enabled;
  constexpr bool identified = cap::sequence_identity_traits<T>::enabled;
  constexpr bool map = requires { cap::capability_model<cap::map, cap::map_traits<T>>::make(); };
  constexpr bool set = requires { cap::capability_model<cap::set, cap::set_traits<T>>::make(); };
  static_assert(!identified || sequence);
  static const auto entries = [] {
    std::array<capability_entry, legacy + sequence + identified + map + set> out{};
    if constexpr (legacy != 0)
      std::copy_n(meta::capabilities::static_capabilities_data<T>(), legacy, out.begin());
    if constexpr (sequence)
      out[legacy] = {cap::contract_id<cap::sequence>(),
                     &cap::detail::intrinsic_binding<cap::sequence, cap::sequence_traits<T>>()};
    if constexpr (identified)
      out[legacy + sequence] = {
          cap::contract_id<cap::sequence_identity>(),
          &cap::detail::intrinsic_binding<cap::sequence_identity,
                                          cap::sequence_identity_traits<T>>()};
    if constexpr (map)
      out[legacy + sequence + identified] = {
          cap::contract_id<cap::map>(),
          &cap::detail::intrinsic_binding<cap::map, cap::map_traits<T>>()};
    if constexpr (set)
      out[legacy + sequence + identified + map] = {
          cap::contract_id<cap::set>(),
          &cap::detail::intrinsic_binding<cap::set, cap::set_traits<T>>()};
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
  return type_record{
      static_type_id<type>(),
      static_type_name<type>(),
      traits::declared_type_guid<type>(),
      value,
      static_type_semantics<type>(),
      builtin_ops_of<type>(),
      intrinsic_entries<type>().data(),
      intrinsic_entries<type>().size(),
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
