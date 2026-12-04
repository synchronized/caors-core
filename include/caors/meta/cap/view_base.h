// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/access.h"
#include "caors/meta/value/any_ref.h"

namespace caors::meta::cap {
template <typename C> class facade_base;
/** @brief 对象级句柄，借用真实宿主与 Facade 选择的同一绑定，不拥有两者。 */
template <typename C, cap::access A> class view_base {
  template <typename> friend class facade_base;

public:
  [[nodiscard]] bool valid() const noexcept { return host_.valid() && binding_; }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] bool is_mutable() const noexcept { return A == cap::access::read_write && valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return host_.get_type(); }
  [[nodiscard]] const void* data() const noexcept { return host_.data(); }
  [[nodiscard]] static constexpr auto access() noexcept -> cap::access { return A; }

protected:
  view_base() = default;
  view_base(any_ref host, const binding<C>* binding) noexcept
      : host_(A == cap::access::read_only
                  ? meta::detail::any_ref_access::from_erased(host.get_type(), host.data(), false)
                  : host),
        binding_(binding) {}
  any_ref host_{};
  const binding<C>* binding_{};
};
} // namespace caors::meta::cap
