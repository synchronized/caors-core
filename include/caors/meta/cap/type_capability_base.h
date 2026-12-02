// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_TYPE_CAPABILITY_BASE_H_
#define CAORS_META_CAP_TYPE_CAPABILITY_BASE_H_

#include "caors/base/result.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/error.h"
#include "caors/meta/value/any_ref.h"
#include <concepts>

namespace caors::meta::cap {
/** @brief 类型级协议句柄。借用已选绑定，绑定宿主时校验原生类型、注册代和权限。 */
template <typename C> class type_capability_base {
  friend class meta::type;

public:
  [[nodiscard]] bool valid() const noexcept { return owner_.valid() && binding_; }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return valid() ? owner_ : meta::type{}; }

  template <access A = access::read_only, typename Contract = C>
    requires std::same_as<Contract, C> && requires { typename Contract::template view_type<A>; }
  [[nodiscard]] result<typename Contract::template view_type<A>> bind(any_ref host) const {
    if (!valid())
      return unexpected{error{registration_errc::unsupported}};
    if (!host.valid() || !owner_.same_context_type(host.get_type()))
      return unexpected{error{registration_errc::invalid_type}};
    if constexpr (A == access::read_write) {
      if (!host.writable())
        return unexpected{error{registration_errc::invalid_field}};
    }
    return typename Contract::template view_type<A>{std::move(host), binding_};
  }

  template <access A = access::read_only, typename Contract = C>
    requires(A == access::read_only && std::same_as<Contract, C> &&
             requires { typename Contract::template view_type<A>; })
  [[nodiscard]] result<typename Contract::template view_type<A>> bind(const_any_ref host) const {
    return bind<A>(meta::detail::any_ref_access::read_only(host));
  }

protected:
  type_capability_base() = default;
  type_capability_base(meta::type owner, const capability_binding<C>* binding) noexcept
      : owner_(std::move(owner)), binding_(binding) {}
  meta::type owner_{};
  const capability_binding<C>* binding_{};
};
} // namespace caors::meta::cap

#endif
