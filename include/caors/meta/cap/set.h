// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SET_H_
#define CAORS_META_CAP_SET_H_

#include "caors/meta/cap/detail/keyed_view_base.h"
#include "caors/meta/cap/set/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap {
/** @brief 集合的类型描述，借用此注册代选中的绑定。 */
class set_facade final : public type_capability_base<set> {
  friend class meta::type;
  set_facade(meta::type owner, const capability_binding<set>* binding) noexcept
      : type_capability_base<set>(owner, binding) {
    const meta::detail::layer_call_guard guard{owner};
    if (!guard || !binding) {
      binding_ = nullptr;
      return;
    }
    auto local = [&](const meta::type& part) {
      return part.valid() && meta::detail::type_access::registry_of(part) ==
                                 meta::detail::type_access::registry_of(owner);
    };
    if (!local(binding->data.key_type(owner)))
      binding_ = nullptr;
  }

public:
  set_facade() = default;
  [[nodiscard]] meta::type key_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.key_type(owner_) : meta::type{};
  }

  [[nodiscard]] bool owns_elements() const noexcept {
    return valid() && binding_->data.owns_elements;
  }
  [[nodiscard]] bool complete_coverage() const noexcept {
    return valid() && binding_->data.complete_coverage;
  }
};
/** @brief 集合对象视图。键只读，访问按原生比较器或哈希等价关系进行。 */
template <cap::access A> class set_view final : public detail::keyed_view_base<set, A> {
  friend class type_capability_base<set>;
  template <cap::access> friend class set_view;
  using base = detail::keyed_view_base<set, A>;
  set_view(any_ref host, const capability_binding<set>* binding) noexcept
      : base(std::move(host), binding) {}
  bool accepts(any_ref key) const {
    return this->valid() && key.valid() &&
           this->binding_->data.key_type(this->get_type()).same_context_type(key.get_type());
  }

public:
  set_view() = default;
  [[nodiscard]] bool contains(any_ref key) const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && accepts(key) && this->binding_->ops.contains(this->data(), key.data());
  }
  /** @brief 复制键，已存在等价键时返回 false。 */
  bool insert(any_ref key) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && accepts(key) && this->binding_->ops.insert &&
           this->binding_->ops.insert(this->host_.mutable_data(), key.data());
  }
  bool erase(any_ref key) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && accepts(key) && this->binding_->ops.erase &&
           this->binding_->ops.erase(this->host_.mutable_data(), key.data());
  }
  /** @brief 同步传递只读借用，回调返回 false 停止。回调期间宿主须保持存活并禁止结构修改。 */
  template <typename F> bool visit(F&& visitor) const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid())
      return false;
    const auto key_type = this->binding_->data.key_type(this->get_type());

    auto call = [&](const void* key, const void*) {
      return static_cast<bool>(
          visitor(meta::detail::any_ref_access::from_erased(key_type, key, false)));
    };
    return this->binding_->ops.visit(this->data(), &call,
                                     [](void* ctx, const void* key, const void* mapped) {
                                       return (*static_cast<decltype(call)*>(ctx))(key, mapped);
                                     });
  }
  [[nodiscard]] set_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
