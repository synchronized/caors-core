// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_NATIVE_TYPE_DESCRIPTOR_MODEL_H_
#define CAORS_META_DETAIL_NATIVE_TYPE_DESCRIPTOR_MODEL_H_

#include "caors/core/type_guid.h"
#include "caors/meta/cap/detail/intrinsic_capabilities.h"
#include "caors/meta/detail/native_type_ops_model.h"
#include "caors/meta/detail/native_type_name.h"
#include "caors/meta/detail/native_type_descriptor.h"
#include "caors/meta/detail/native_type_descriptor_fwd.h"

#include <type_traits>

namespace caors::meta::detail {

template <typename T> [[nodiscard]] const native_type_descriptor* native_descriptor_of() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (!std::is_same_v<T, type>) {
    return native_descriptor_of<type>();
  } else if constexpr (!std::is_object_v<type> || !requires { sizeof(type); }) {
    return nullptr;
  } else {
    static const native_type_descriptor descriptor = [] {
      native_type_descriptor result{type_id_of<type>(),
                                    sizeof(type),
                                    alignof(type),
                                    storage_for<type>(),
                                    {value_construct_fn_of<type>(), value_assign_fn_of<type>(),
                                     value_move_assign_fn_of<type>()},
                                    cap::detail::intrinsic_capabilities<type>(),
                                    native_type_name<type>(),
                                    core::declared_type_guid<type>(),
                                    cap::wrapper_semantics::none,
                                    false,
                                    !core::declared_type_name<type>().empty(),
                                    {},
                                    nullptr};
      // 只记录目标类型的取号和解析函数，构造描述符时不进入关联描述符的初始化。
      if constexpr (std::is_pointer_v<type>) {
        using target = std::remove_cv_t<std::remove_pointer_t<type>>;
        result.wrapper = cap::wrapper_semantics::inline_value;
        result.nullable = true;
        result.wrapped_id = type_id_of<target>();
        result.wrapped_type = &native_descriptor_of<target>;
      } else if constexpr (cap::wrapper_traits<type>::is_wrapper) {
        using traits = cap::wrapper_traits<type>;
        using target = typename traits::wrapped_type;
        result.wrapper = traits::semantics;
        result.nullable = traits::nullable;
        result.wrapped_id = type_id_of<target>();
        result.wrapped_type = &native_descriptor_of<target>;
      }
      return result;
    }();
    return &descriptor;
  }
}

} // namespace caors::meta::detail

#endif
