// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"

#include <optional>
#include <span>

namespace caors::meta::cap {
/** @brief 查询枚举声明；名称和条目视图借用本注册代的完整绑定。 */
class enumeration_facade final : public type_capability_base<enumeration> {
  friend class meta::type;
  using type_capability_base<enumeration>::type_capability_base;

public:
  enumeration_facade() = default;
  /** @brief 返回本注册代中的底层整数类型。 */
  [[nodiscard]] meta::type underlying_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    if (!guard || !valid() || !binding_->data.underlying_type)
      return {};
    auto underlying = binding_->data.underlying_type(owner_);
    return underlying && meta::detail::type_access::registry_of(underlying) ==
                             meta::detail::type_access::registry_of(owner_)
               ? underlying
               : meta::type{};
  }
  /** @brief 指示绑定使用有符号的规范数值。 */
  [[nodiscard]] bool is_signed() const noexcept { return valid() && binding_->data.is_signed; }
  [[nodiscard]] std::span<const enumeration_entry> entries() const noexcept {
    return valid() ? std::span<const enumeration_entry>{binding_->data.entries}
                   : std::span<const enumeration_entry>{};
  }
  [[nodiscard]] const enumeration_entry* find(std::string_view name) const noexcept {
    return valid() ? binding_->data.find(name) : nullptr;
  }
  [[nodiscard]] const enumeration_entry* find(enumeration_number value) const noexcept {
    return valid() ? binding_->data.find(value) : nullptr;
  }
};
/** @brief 对真实宿主精确读写枚举；未登记的名称不会触发字符串驻留。 */
template <access A>
class enumeration_view final : public type_capability_view_base<enumeration, A> {
  friend class type_capability_base<enumeration>;
  template <cap::access> friend class enumeration_view;
  using base = type_capability_view_base<enumeration, A>;
  enumeration_view(any_ref host, const capability_binding<enumeration>* b) noexcept
      : base(std::move(host), b) {}

public:
  enumeration_view() = default;
  [[nodiscard]] std::optional<enumeration_number> read() const noexcept {
    const meta::detail::layer_call_guard guard{this->get_type()};
    const void* host = this->data();
    if (!guard || !host || !this->binding_)
      return {};
    return this->binding_->ops.read(host);
  }
  [[nodiscard]] bool write(enumeration_number v) const noexcept
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    void* host = this->host_.mutable_data();
    if (!guard || !host || !this->binding_ || !this->binding_->ops.write)
      return false;
    return this->binding_->ops.write(host, v, this->binding_->data);
  }
  [[nodiscard]] enumeration_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
