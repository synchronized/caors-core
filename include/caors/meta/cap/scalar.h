// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/cap/facade_base.h"
#include "caors/meta/cap/view_base.h"

namespace caors::meta::cap {
/** @brief 查询标量的规范类型，并把选定绑定用于同代宿主。 */
class scalar_facade final : public facade_base<scalar> {
  friend class meta::type;
  using facade_base<scalar>::facade_base;

public:
  scalar_facade() = default;
  [[nodiscard]] scalar_kind kind() const noexcept {
    return valid() ? binding_->ops.kind : scalar_kind::none;
  }
  template <canonical_scalar T> [[nodiscard]] bool holds() const noexcept {
    return valid() && binding_->ops.holds<T>();
  }
};

/** @brief 按规范类型访问借用的标量；读出的字符串视图随原文本失效。 */
template <access A> class scalar_view final : public view_base<scalar, A> {
  friend class facade_base<scalar>;
  template <cap::access> friend class scalar_view;
  using base = view_base<scalar, A>;
  scalar_view(basic_any_ref<A> host, const binding<scalar>* binding) noexcept
      : base(std::move(host), binding) {}

public:
  scalar_view() = default;
  /** @brief 规范类型不匹配或没有读取操作时返回 false。 */
  template <canonical_scalar T> [[nodiscard]] bool read(T& value) const {
    if (!this->valid())
      return false;
    auto fn = this->binding_->ops.template reader<T>();
    return fn && fn(this->data(), value);
  }
  /** @brief 写入精确匹配的规范值；只读视图不提供此操作。 */
  template <canonical_scalar T>
  [[nodiscard]] bool write(T value) const
    requires(A == cap::access::read_write)
  {
    if (!this->valid())
      return false;
    auto fn = this->binding_->ops.template writer<T>();
    return fn && fn(this->host_.data(), value);
  }
  [[nodiscard]] scalar_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
