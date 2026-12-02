// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/enumeration/model.h"
#include "caors/meta/cap/enumeration/std.h"

namespace caors::meta::detail {
/** @brief 候选类型的有序枚举声明，代理按局部下标定位，提交时整体移交绑定。 */
template <typename E> struct enumeration_registration {
  using traits = cap::enumeration_traits<E>;
  cap::capability_binding<cap::enumeration> binding =
      cap::capability_model<cap::enumeration, traits>::make();

  error add(string_name name, E value) {
    if (!name)
      return registration_errc::invalid_type;
    if (binding.data.find(name.view()))
      return registration_errc::duplicate_name;
    binding.data.entries.emplace_back(name, traits::read(value));
    return {};
  }
  template <typename M> error annotate(std::size_t index, M&& annotation) {
    return binding.data.entries[index].metadata().template emplace<std::remove_cvref_t<M>>(
        std::forward<M>(annotation));
  }
};
} // namespace caors::meta::detail
