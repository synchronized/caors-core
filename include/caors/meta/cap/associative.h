// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_ASSOCIATIVE_H_
#define CAORS_META_CAP_ASSOCIATIVE_H_

#include "caors/meta/cap/detail/keyed_view_base.h"
#include "caors/meta/cap/associative/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/key_step.h"
#include "caors/meta/value/value_ref.h"
namespace caors::meta::cap {
/** @brief 映射的类型描述，借用此注册代选中的绑定。 */
class associative_facade final : public type_capability_base<associative> {
  friend class meta::type;
  associative_facade(meta::type owner, const capability_binding<associative>* binding) noexcept
      : type_capability_base<associative>(owner, binding) {
    const meta::detail::layer_call_guard guard{owner};
    if (!guard || !binding) {
      binding_ = nullptr;
      return;
    }
    auto local = [&](const meta::type& part) {
      return part.valid() && meta::detail::type_access::registry_of(part) ==
                                 meta::detail::type_access::registry_of(owner);
    };
    if (!local(binding->data.key_type(owner)) || !local(binding->data.mapped_type(owner)))
      binding_ = nullptr;
  }

public:
  associative_facade() = default;
  [[nodiscard]] meta::type key_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.key_type(owner_) : meta::type{};
  }
  [[nodiscard]] meta::type mapped_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.mapped_type(owner_) : meta::type{};
  }
  [[nodiscard]] bool owns_elements() const noexcept {
    return valid() && binding_->data.owns_elements;
  }
  [[nodiscard]] bool complete_coverage() const noexcept {
    return valid() && binding_->data.complete_coverage;
  }
};
/** @brief 映射对象视图。键只读，访问按原生比较器或哈希等价关系进行。 */
template <cap::access A> class associative_view final : public detail::keyed_view_base<associative, A> {
  friend class type_capability_base<associative>;
  template <cap::access> friend class associative_view;
  using base = detail::keyed_view_base<associative, A>;
  associative_view(any_ref host, const capability_binding<associative>* binding) noexcept
      : base(std::move(host), binding) {}
  bool accepts(any_ref key) const {
    return this->valid() && key.valid() &&
           this->binding_->data.key_type(this->get_type()).same_context_type(key.get_type());
  }

public:
  associative_view() = default;
  [[nodiscard]] bool contains(any_ref key) const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && accepts(key) && this->binding_->ops.contains(this->data(), key.data());
  }
  /** @brief 拥有键的副本，每次使用按宿主的原生等价关系重新定位映射值。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> find(any_ref key) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !accepts(key))
      return {};
    auto saved = key_step::copy(key);
    return saved ? ref::bound_mapped(this->host_, this->binding_, *saved) : ref{};
  }
  /** @brief 复用路径已持有的键；返回的位置独立持有同一键。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> find(const key_step& key) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && accepts(key.ref()) ? ref::bound_mapped(this->host_, this->binding_, key)
                                       : ref{};
  }
  /** @brief 成功后消费候选。重复键、类型或注册代不匹配时保留候选。 */
  bool insert(any_ref key, any&& value) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !accepts(key) || !value.valid() || !this->binding_->ops.insert ||
        !this->binding_->data.mapped_type(this->get_type()).same_context_type(value.get_type()))
      return false;
    const auto host = reinterpret_cast<std::uintptr_t>(this->data());
    const auto candidate = reinterpret_cast<std::uintptr_t>(value.data());
    if ((host >= candidate && host - candidate < value.size()) || contains(key))
      return false;
    if (!this->binding_->ops.insert(this->host_.mutable_data(), key.data(), value.mutable_data()))
      return false;
    value.reset();
    return true;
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
    const auto mapped_type = this->binding_->data.mapped_type(this->get_type());
    auto call = [&](const void* key, const void* mapped) {
      return static_cast<bool>(
          visitor(meta::detail::any_ref_access::from_erased(key_type, key, false),
                  meta::detail::any_ref_access::from_erased(mapped_type, mapped, false)));
    };
    return this->binding_->ops.visit(this->data(), &call,
                                     [](void* ctx, const void* key, const void* mapped) {
                                       return (*static_cast<decltype(call)*>(ctx))(key, mapped);
                                     });
  }
  [[nodiscard]] associative_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
