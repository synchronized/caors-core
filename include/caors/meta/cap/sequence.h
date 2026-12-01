// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_H_
#define CAORS_META_CAP_SEQUENCE_H_

#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/value/value_ref.h"

namespace caors::meta::cap {
/** @brief 序列的类型级查询，绑定宿主前即可取得本代元素描述。 */
class sequence_facade final : public type_capability_base<sequence> {
  friend class meta::type;
  using type_capability_base<sequence>::type_capability_base;

public:
  sequence_facade() = default;
  [[nodiscard]] meta::type element_type() const noexcept {
    return valid() ? binding_->data.element_type(owner_) : meta::type{};
  }
  [[nodiscard]] bool owns_elements() const noexcept {
    return valid() && binding_->ops.owns_elements;
  }
  [[nodiscard]] bool complete_coverage() const noexcept {
    return valid() && binding_->ops.complete_coverage;
  }
  [[nodiscard]] std::size_t fixed_extent() const noexcept {
    return valid() ? binding_->ops.fixed_size : dynamic_sequence_size;
  }
};

/** @brief 绑定到真实宿主的序列视图。位置在每次操作时按下标重新定位。 */
template <cap::access A> class sequence_view final : public type_capability_view_base<sequence, A> {
  friend class type_capability_base<sequence>;
  template <cap::access> friend class sequence_view;
  using base = type_capability_view_base<sequence, A>;
  sequence_view(any_ref host, const capability_binding<sequence>* binding) noexcept
      : base(std::move(host), binding) {}

public:
  sequence_view() = default;
  [[nodiscard]] std::size_t size() const {
    return this->valid() ? this->binding_->ops.size(this->data()) : 0;
  }
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> at(std::size_t index) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    if (!this->valid())
      return {};
    return ref::bound_element(this->host_, this->binding_, nullptr, index, {});
  }
  [[nodiscard]] sequence_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
