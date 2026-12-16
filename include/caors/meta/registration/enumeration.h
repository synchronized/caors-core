// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/cap/enumeration/model.h"
#include "caors/meta/cap/enumeration/std.h"
#include "caors/meta/detail/type/member_indices.h"

namespace caors::meta::detail {
/** @brief 候选类型的有序枚举声明，代理按局部下标定位，提交时整体移交绑定。 */
template <typename E> struct enumeration_registration {
  using traits = cap::enumeration_traits<E>;
  static auto make() { return cap::model<cap::enumeration, traits>::make(); }

  [[nodiscard]] static result<enum_value_index> add(cap::binding<cap::enumeration>& binding,
                                                    string_name name, E value) {
    if (!name)
      return unexpected{error{registration_errc::invalid_type}};
    if (binding.data.find(name.view()))
      return unexpected{error{registration_errc::duplicate_name}};
    binding.data.entries.emplace_back(name, traits::read(value));
    return binding.data.entries.size() - 1;
  }
  template <typename M>
  static error annotate(cap::binding<cap::enumeration>& binding, enum_value_index index,
                        M&& annotation) {
    return binding.data.entries[index].metadata().template emplace<std::remove_cvref_t<M>>(
        std::forward<M>(annotation));
  }
};
} // namespace caors::meta::detail
