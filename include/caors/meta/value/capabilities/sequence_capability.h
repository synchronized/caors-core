// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_CAPABILITIES_SEQUENCE_CAPABILITY_H_
#define CAORS_META_VALUE_CAPABILITIES_SEQUENCE_CAPABILITY_H_

#include "caors/meta/capability_bind.h"
#include "caors/meta/type_ops.h"
#include "caors/meta/value/view_factory.h"

namespace caors::meta {

template <> struct capability_bind_traits<sequence_view> {
  using view_type = sequence_view;
  static constexpr bool supported = true;
  [[nodiscard]] static view_type bind(meta::type owner, const sequence_ops* ops,
                                      any_ref host) noexcept {
    if (!ops || !host.valid() || !owner.same_context_type(host.get_type()))
      return {};
    const auto element = owner.kind() == type_kind::sequence
                             ? owner.get_value_type()
                             : (ops->get_value_type ? ops->get_value_type() : meta::type{});
    return sequence_view{owner, ops, element, host.data(), host.writable()};
  }
};

/** @brief 顺序容器的类型级能力 facade。 */
class sequence_capability final : public type_capability_base<sequence_ops, sequence_view> {
public:
  using base_type = type_capability_base<sequence_ops, sequence_view>;

  sequence_capability() noexcept = default;
  explicit sequence_capability(meta::type owner) noexcept {
    type_ = owner;
    if (const auto* binding = detail::selected_binding<cap::sequence>(owner)) {
      ops_ = &binding->ops;
      element_ = binding->data.element_type(owner);
    } else {
      ops_ = static_cast<const sequence_ops*>(
          detail::find_type_static_capability(owner, capability_key_of<sequence_ops>()));
      if (ops_)
        element_ = owner.kind() == type_kind::sequence
                       ? owner.get_value_type()
                       : (ops_->get_value_type ? ops_->get_value_type() : meta::type{});
    }
  }

  [[nodiscard]] sequence_view bind(any_ref host) const noexcept {
    if (!valid() || !host.valid() || !type_.same_context_type(host.get_type()))
      return {};
    return sequence_view{type_, ops_, element_, host.data(), host.writable()};
  }

  [[nodiscard]] meta::type get_value_type() const noexcept {
    return valid() ? element_ : meta::type{};
  }

private:
  meta::type element_{};
};

} // namespace caors::meta

#endif
