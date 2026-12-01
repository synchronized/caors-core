// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_REPRESENTATION_H_
#define CAORS_META_CAP_REPRESENTATION_H_

#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/detail/type_access.h"
namespace caors::meta::cap {
/** @brief 在本代的原生类型与表达类型之间进行一次转换。 */
class representation_facade final : public type_capability_base<representation> {
  friend class meta::type;
  representation_facade(meta::type owner,
                        const capability_binding<representation>* binding) noexcept
      : type_capability_base(owner, binding) {
    if (!binding)
      return;
    rep_ = binding->data.representation_type(owner);
    if (!rep_ || rep_.id() != binding->data.native_id ||
        meta::detail::type_access::registry_of(owner) !=
            meta::detail::type_access::registry_of(rep_))
      binding_ = nullptr;
  }
  meta::type rep_{};
  result<any> convert(representation_ops::convert call, const any_ref& src, const meta::type& input,
                      const meta::type& output, memory_resource* r) const {
    if (!call)
      return unexpected{error{registration_errc::unsupported}};
    if (!src.valid() || !input.same_context_type(src.get_type()))
      return unexpected{error{registration_errc::invalid_type}};
    auto value = call(src, output, r);
    if (value && !output.same_context_type(value->get_type()))
      return unexpected{error{registration_errc::invalid_type}};
    return value;
  }

public:
  representation_facade() = default;
  [[nodiscard]] meta::type representation_type() const noexcept {
    return valid() ? rep_ : meta::type{};
  }
  [[nodiscard]] bool can_encode() const noexcept { return valid() && binding_->ops.to; }
  [[nodiscard]] bool can_decode() const noexcept { return valid() && binding_->ops.from; }
  /** @brief 成功时返回独立表达值，结果资源须活过返回的 Any。 */
  [[nodiscard]] result<any> to_representation(const any_ref& src,
                                              memory_resource* resource = nullptr) const {
    return convert(valid() ? binding_->ops.to : nullptr, src, owner_, rep_, resource);
  }
  /** @brief 从表达值完整构造原生对象。 */
  [[nodiscard]] result<any> from_representation(const any_ref& src,
                                                memory_resource* resource = nullptr) const {
    return convert(valid() ? binding_->ops.from : nullptr, src, rep_, owner_, resource);
  }
};
} // namespace caors::meta::cap

#endif
