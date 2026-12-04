// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_BINDING_H_
#define CAORS_META_CAP_BINDING_H_

#include "caors/meta/cap/contract.h"

namespace caors::meta::cap {
namespace detail {
template <typename C, typename = void> struct binding_data {
  using type = empty_data;
};
template <typename C> struct binding_data<C, std::void_t<typename C::data_type>> {
  using type = typename C::data_type;
};
}

/** @brief 冻结后整体使用的协议函数表与配置，宿主和注册代须活过借用者。 */
template <typename Contract> struct capability_binding {
  typename Contract::ops_type ops{};
#if defined(_MSC_VER)
  [[msvc::no_unique_address]]
#else
  [[no_unique_address]]
#endif
  typename detail::binding_data<Contract>::type data{};
};
namespace detail {
template <typename Contract> auto selected_bulk(const capability_binding<Contract>& binding) {
  return binding.data.select_bulk ? binding.data.select_bulk(binding) : nullptr;
}
}
} // namespace caors::meta::cap

namespace caors::meta {
class type;
}

namespace caors::meta::cap::detail {
[[nodiscard]] CAORS_API const void* find_contract_binding(const meta::type& owner,
                                                          cap::capability_id id) noexcept;
template <typename C>
const cap::capability_binding<C>* selected_binding(const meta::type& owner) noexcept {
  return static_cast<const cap::capability_binding<C>*>(
      find_contract_binding(owner, cap::contract_id<C>()));
}
} // namespace caors::meta::cap::detail

#endif
