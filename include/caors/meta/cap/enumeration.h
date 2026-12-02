// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include <optional>
#include <span>

namespace caors::meta::cap {
/** @brief 查询枚举声明；名称和条目视图借用本注册代的完整绑定。 */
class enumeration_facade final : public type_capability_base<enumeration> {
  friend class meta::type;
  using type_capability_base<enumeration>::type_capability_base;

public:
  enumeration_facade() = default;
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
    if (!this->valid())
      return {};
    return this->binding_->ops.read(this->data());
  }
  [[nodiscard]] bool write(enumeration_number v) const noexcept
    requires(A == cap::access::read_write)
  {
    if (!this->valid() || !this->binding_->ops.write)
      return false;
    return this->binding_->ops.write(this->host_.mutable_data(), v, this->binding_->data);
  }
  [[nodiscard]] enumeration_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
