// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_guid.h"
#include "caors/meta/cap/detail/intrinsic_bindings.h"
#include "caors/meta/detail/native_type_ops_model.h"
#include "caors/meta/detail/native_type_name.h"
#include "caors/meta/detail/type_descriptor.h"
#include "caors/meta/detail/type_descriptor_fwd.h"

#include <type_traits>

namespace caors::meta::detail {

template <class T>
constexpr auto borrowed_text_reader() noexcept -> std::string_view (*)(const void*) noexcept {
  if constexpr (std::is_same_v<T, std::string_view>)
    return
        [](const void* object) noexcept { return *static_cast<const std::string_view*>(object); };
  else
    return nullptr;
}

template <typename T> [[nodiscard]] const type_descriptor* type_descriptor_of() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (!std::is_same_v<T, type>) {
    return type_descriptor_of<type>();
  } else if constexpr (!std::is_object_v<type> || !requires { sizeof(type); }) {
    return nullptr;
  } else {
    static const type_descriptor descriptor{type_id_of<type>(),
                                            sizeof(type),
                                            alignof(type),
                                            storage_for<type>(),
                                            {value_construct_fn_of<type>(),
                                             value_assign_fn_of<type>(),
                                             value_move_assign_fn_of<type>()},
                                            cap::detail::intrinsic_bindings<type>(),
                                            &native_type_name<type>,
                                            identity::declared_type_guid<type>(),
                                            identity::declared_type_name<type>(),
                                            borrowed_text_reader<type>()};
    return &descriptor;
  }
}

} // namespace caors::meta::detail
