// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_IDENTITY_REFERENCE_H_
#define CAORS_META_CAP_IDENTITY_REFERENCE_H_

#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap {
/** @brief 引用类型的域和声明目标；二者可在引用为空时查询。 */
class identity_reference_facade final : public type_capability_base<identity_reference> {
  friend class meta::type;
  identity_reference_facade(meta::type owner,
                            const capability_binding<identity_reference>* b) noexcept
      : type_capability_base(owner, b) {
    if (!b)
      return;
    const auto target = b->data.target_type(owner);
    if (!target || meta::detail::type_access::registry_of(owner) !=
                       meta::detail::type_access::registry_of(target))
      binding_ = nullptr;
  }

public:
  identity_reference_facade() = default;
  [[nodiscard]] base::type_id domain() const noexcept {
    return valid() ? binding_->data.domain : base::type_id{};
  }
  [[nodiscard]] meta::type target_type() const noexcept {
    return valid() ? binding_->data.target_type(owner_) : meta::type{};
  }
};
/** @brief 仅借用引用宿主。读写不要求目标存在。 */
template <cap::access A>
class identity_reference_view final : public type_capability_view_base<identity_reference, A> {
  friend class type_capability_base<identity_reference>;
  template <cap::access> friend class identity_reference_view;
  using base_type = type_capability_view_base<identity_reference, A>;
  identity_reference_view(any_ref host, const capability_binding<identity_reference>* b) noexcept
      : base_type(std::move(host), b) {}

public:
  identity_reference_view() = default;
  /** @brief 读取身份。成功读取的 nil 是有效的空引用。 */
  [[nodiscard]] result<base::guid> read() const {
    if (!this->valid())
      return unexpected{error{registration_errc::invalid_type}};
    return this->binding_->ops.read(this->data());
  }
  /** @brief 写入身份，传入 nil 清空引用。 */
  bool write(base::guid id) const
    requires(A == cap::access::read_write)
  {
    return this->valid() && this->binding_->ops.write &&
           this->binding_->ops.write(this->host_.mutable_data(), id);
  }
  [[nodiscard]] identity_reference_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
