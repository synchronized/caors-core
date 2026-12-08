// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/binding.h"
#include "caors/meta/detail/type_data.h"
#include "caors/meta/error.h"

namespace caors::meta::registration::detail {

/** @brief 校验整份绑定并按协议标识保存，供各注册入口共用。 */
template <typename C>
[[nodiscard]] error add_binding(meta::detail::type_data& record, cap::binding<C> binding) {
  if constexpr (requires { C::validate(binding); }) {
    if (!C::validate(binding))
      return registration_errc::invalid_argument;
  }
  return record.add_owned_capability(
      cap::contract_id<C>(),
      cap::detail::make_owned_capability(std::move(binding), record.resource()));
}

} // namespace caors::meta::registration::detail
