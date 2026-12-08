// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/meta/cap/facade_base.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/view_base.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type/resolve_native_type.h"
#include "caors/meta/value/value_ref.h"

namespace caors::meta::cap {
namespace detail {
[[nodiscard]] CAORS_API containers::vector<meta::type> owned_candidates(const meta::type& owner,
                                                                        type_id key);
inline const owned_candidate* candidate_for(const meta::type& owner, const meta::type& actual,
                                            type_id key) {
  if (!actual || meta::detail::type_access::registry_of(owner) !=
                     meta::detail::type_access::registry_of(actual))
    return nullptr;
  const auto* record = meta::detail::type_access::registered_data_of(actual);
  if (!record)
    return nullptr;
  const auto* declarations = static_cast<const owned_candidate_declarations*>(
      record->find_capability(type_id_of<owned_candidate_declarations>()));
  return declarations ? declarations->find(key) : nullptr;
}
}
/** @brief 查询声明基类和本代显式授权的可创建类型。 */
class owned_object_facade final : public facade_base<owned_object> {
  friend class meta::type;
  using facade_base<owned_object>::facade_base;

public:
  owned_object_facade() = default;
  [[nodiscard]] meta::type base_type() const noexcept {
    return valid() ? binding_->data.base_type(owner_) : meta::type{};
  }
  [[nodiscard]] containers::vector<meta::type> candidates() const {
    return valid() ? detail::owned_candidates(owner_, binding_->data.candidate_key)
                   : containers::vector<meta::type>{};
  }
};
/** @brief 只借用宿主；替换或清空所有者会使先前的对象借用失效。 */
template <access A> class owned_object_view final : public view_base<owned_object, A> {
  friend class facade_base<owned_object>;
  template <cap::access> friend class owned_object_view;
  using base = view_base<owned_object, A>;
  owned_object_view(basic_any_ref<A> host, const binding<owned_object>* b) noexcept
      : base(std::move(host), b) {}

public:
  owned_object_view() = default;
  /** @brief 按动态类型定位对象，宿主清空或替换为其他类型时位置暂不可用。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> locate(type_id actual) const;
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
    return meta::detail::make_type_view(meta::detail::type_access::registry_of(owner), id, nullptr);
  }
  [[nodiscard]] basic_any_ref<A> object() const noexcept {
    auto type = dynamic_type();
    if (!type)
      return {};
    if constexpr (A == cap::access::read_write) {
      if (this->binding_->ops.mutable_address)
        return meta::detail::any_ref_access::from_erased(
            type, this->binding_->ops.mutable_address(this->host_.data()));
      return {};
    } else
      return meta::detail::any_ref_access::from_erased(type,
                                                       this->binding_->ops.address(this->data()));
  }
  /** @brief 就地构造指定候选。构造失败时原所有者继续持有原对象。 */
  bool emplace(const meta::type& actual) const
    requires(A == cap::access::read_write)
  {
    if (!this->valid())
      return false;
    const auto* candidate =
        detail::candidate_for(this->get_type(), actual, this->binding_->data.candidate_key);
    if (!candidate || !candidate->create)
      return false;
    candidate->create(this->host_.data());
    return true;
  }
  bool reset() const noexcept
    requires(A == cap::access::read_write)
  {
    if (!this->valid() || !this->binding_->ops.reset)
      return false;
    this->binding_->ops.reset(this->host_.data());
    return true;
  }
  [[nodiscard]] owned_object_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap
