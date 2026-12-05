// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/tuple/contract.h"
#include "caors/meta/cap/facade_base.h"
#include "caors/meta/cap/view_base.h"

namespace caors::meta::cap {
/** @brief 固定位置的类型级查询，支持在绑定实例前查询元数和元素类型。 */
class tuple_facade final : public facade_base<tuple> {
  friend class meta::type;
  using facade_base<tuple>::facade_base;

public:
  tuple_facade() = default;
  [[nodiscard]] std::size_t size() const noexcept {
    return valid() ? binding_->ops.elements.size() : 0;
  }
  /** @brief 越界或宿主失效时返回无效类型。 */
  [[nodiscard]] meta::type element_type(std::size_t index) const noexcept {
    return valid() && index < binding_->ops.elements.size()
               ? binding_->ops.elements[index].type(owner_)
               : meta::type{};
  }
};

/** @brief 借用固定位置的真实元素。宿主须持续存活，权限同时受宿主与该位置限制。 */
template <cap::access A> class tuple_view final : public view_base<tuple, A> {
  friend class facade_base<tuple>;
  template <cap::access> friend class tuple_view;
  using view_base<tuple, A>::view_base;

public:
  tuple_view() = default;
  [[nodiscard]] std::size_t size() const noexcept {
    return this->valid() ? this->binding_->ops.elements.size() : 0;
  }
  /** @brief 借用下标处的元素，越界或元素不支持所请求的权限时返回空引用。通过 as_const().at(index)
   * 可读取只读元素。 */
  [[nodiscard]] basic_any_ref<A> at(std::size_t index) const noexcept {
    if (!this->valid() || index >= this->binding_->ops.elements.size())
      return {};
    const auto& slot = this->binding_->ops.elements[index];
    const auto type = slot.type(this->get_type());
    if constexpr (A == cap::access::read_write) {
      auto* value = slot.mutable_element ? slot.mutable_element(this->host_.data()) : nullptr;
      return meta::detail::any_ref_access::from_erased(type, value);
    } else
      return meta::detail::any_ref_access::from_erased(type, slot.element(this->data()));
  }
  [[nodiscard]] tuple_view<cap::access::read_only> as_const() const noexcept {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
