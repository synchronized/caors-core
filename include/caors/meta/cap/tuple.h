// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_TUPLE_H_
#define CAORS_META_CAP_TUPLE_H_

#include "caors/meta/cap/tuple/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"

namespace caors::meta::cap {
/** @brief 固定位置的类型级查询，支持在绑定实例前查询元数和元素类型。 */
class tuple_facade final : public type_capability_base<tuple> {
  friend class meta::type;
  using type_capability_base<tuple>::type_capability_base;

public:
  tuple_facade() = default;
  [[nodiscard]] std::size_t size() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->ops.elements.size() : 0;
  }
  /** @brief 越界或宿主失效时返回无效类型。 */
  [[nodiscard]] meta::type element_type(std::size_t index) const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() && index < binding_->ops.elements.size()
               ? binding_->ops.elements[index].type(owner_)
               : meta::type{};
  }
};

/** @brief 借用固定位置的真实元素。宿主须持续存活，权限同时受宿主与该位置限制。 */
template <cap::access A> class tuple_view final : public type_capability_view_base<tuple, A> {
  friend class type_capability_base<tuple>;
  template <cap::access> friend class tuple_view;
  using type_capability_view_base<tuple, A>::type_capability_view_base;

public:
  tuple_view() = default;
  [[nodiscard]] std::size_t size() const noexcept {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() ? this->binding_->ops.elements.size() : 0;
  }
  /** @brief 借用下标处的元素，越界或无法借用时返回无效引用。 */
  [[nodiscard]] any_ref at(std::size_t index) const noexcept {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || index >= this->binding_->ops.elements.size())
      return {};
    const auto& slot = this->binding_->ops.elements[index];
    const auto type = slot.type(this->get_type());
    if constexpr (A == cap::access::read_write) {
      if (slot.mutable_element)
        if (auto* value = slot.mutable_element(this->host_.mutable_data()))
          return meta::detail::any_ref_access::from_erased(type, value, true);
    }
    return meta::detail::any_ref_access::from_erased(type, slot.element(this->data()), false);
  }
  [[nodiscard]] tuple_view<cap::access::read_only> as_const() const noexcept {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
