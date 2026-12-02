// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/containers.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/detail/type_view.h"

namespace caors::meta::cap {
namespace detail {
[[nodiscard]] CAORS_API base::vector<meta::type> owned_candidates(const meta::type& owner,
                                                                  capability_key key);
inline const owned_candidate* candidate_for(const meta::type& owner, const meta::type& actual,
                                            capability_key key) {
  if (!actual || meta::detail::type_access::registry_of(owner) !=
                     meta::detail::type_access::registry_of(actual))
    return nullptr;
  const auto* record = meta::detail::type_access::registered_data_of(actual);
  if (!record)
    return nullptr;
  const auto* declarations = static_cast<const owned_candidate_declarations*>(
      record->find_capability(capability_key_of<owned_candidate_declarations>()));
  return declarations ? declarations->find(key) : nullptr;
}
}
/** @brief 查询声明基类和本代显式授权的可创建类型。 */
class owned_object_facade final : public type_capability_base<owned_object> {
  friend class meta::type;
  using type_capability_base<owned_object>::type_capability_base;

public:
  owned_object_facade() = default;
  [[nodiscard]] meta::type base_type() const noexcept {
    return valid() ? binding_->data.base_type(owner_) : meta::type{};
  }
  [[nodiscard]] base::vector<meta::type> candidates() const {
    return valid() ? detail::owned_candidates(owner_, binding_->data.candidate_key)
                   : base::vector<meta::type>{};
  }
};
/** @brief 只借用宿主；替换或清空所有者会使先前的对象借用失效。 */
template <access A>
class owned_object_view final : public type_capability_view_base<owned_object, A> {
  friend class type_capability_base<owned_object>;
  template <cap::access> friend class owned_object_view;
  using base = type_capability_view_base<owned_object, A>;
  owned_object_view(any_ref host, const capability_binding<owned_object>* b) noexcept
      : base(std::move(host), b) {}

public:
  owned_object_view() = default;
  [[nodiscard]] bool has_value() const noexcept {
    return this->valid() && this->binding_->ops.address(this->data());
  }
  /** @brief 未登记的派生类型保留原生身份，但没有可借用的反射描述。 */
  [[nodiscard]] meta::type dynamic_type() const noexcept {
    if (!has_value())
      return {};
    const auto owner = this->get_type();
    const auto id = this->binding_->ops.dynamic_id(this->data());
    const auto declared = this->binding_->data.base_type(owner);
    if (declared.id() == id)
      return declared;
    return meta::detail::make_type_view(*meta::detail::type_access::registry_of(owner), id,
                                        nullptr);
  }
  [[nodiscard]] any_ref object() const noexcept {
    auto type = dynamic_type();
    if (!type)
      return {};
    if constexpr (A == cap::access::read_write) {
      if (this->binding_->ops.mutable_address)
        return meta::detail::any_ref_access::from_erased(
            type, this->binding_->ops.mutable_address(this->host_.mutable_data()), true);
    }
    return meta::detail::any_ref_access::from_erased(
        type, this->binding_->ops.address(this->data()), false);
  }
  /** @brief 就地构造指定候选。构造失败时原所有者继续持有原对象。 */
  bool emplace(const meta::type& actual) const
    requires(A == cap::access::read_write)
  {
    if (!this->valid())
      return false;
    meta::detail::layer_call_guard guard{actual};
    if (!guard)
      return false;
    const auto* candidate =
        detail::candidate_for(this->get_type(), actual, this->binding_->data.candidate_key);
    if (!candidate || !candidate->create)
      return false;
    candidate->create(this->host_.mutable_data());
    return true;
  }
  bool reset() const noexcept
    requires(A == cap::access::read_write)
  {
    if (!this->valid() || !this->binding_->ops.reset)
      return false;
    this->binding_->ops.reset(this->host_.mutable_data());
    return true;
  }
  [[nodiscard]] owned_object_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
