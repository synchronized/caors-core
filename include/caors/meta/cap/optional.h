// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_OPTIONAL_H_
#define CAORS_META_CAP_OPTIONAL_H_

#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/value_ref.h"
namespace caors::meta::cap {
/** @brief 可空宿主的类型级能力，可在实例为空时查询元素类型。 */
class optional_facade final : public type_capability_base<optional> {
  friend class meta::type;
  optional_facade(meta::type owner, const capability_binding<optional>* binding) noexcept
      : type_capability_base<optional>(owner, binding) {
    const meta::detail::layer_call_guard guard{owner};
    if (!guard) {
      binding_ = nullptr;
      return;
    }
    if (binding) {
      auto element = binding->data.value_type(owner);
      if (!element || meta::detail::type_access::registry_of(owner) !=
                          meta::detail::type_access::registry_of(element))
        binding_ = nullptr;
    }
  }

public:
  optional_facade() = default;
  [[nodiscard]] meta::type value_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.value_type(owner_) : meta::type{};
  }
};
/** @brief 可空值的实例视图。宿主和注册代须活过视图及其位置。 */
template <cap::access A> class optional_view final : public type_capability_view_base<optional, A> {
  friend class type_capability_base<optional>;
  template <cap::access> friend class optional_view;
  using base = type_capability_view_base<optional, A>;
  optional_view(any_ref host, const capability_binding<optional>* binding) noexcept
      : base(std::move(host), binding) {}

public:
  optional_view() = default;
  [[nodiscard]] bool has_value() const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    const void* host = this->data();
    return guard && host && this->binding_ && this->binding_->ops.has_value(host);
  }
  /** @brief 创建跨清空和重建的元素位置；空宿主的位置有效但暂不可读写。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> value() const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() ? ref::bound_optional(this->host_, this->binding_) : ref{};
  }
  /** @brief 用候选重建所含值。成功后清空候选并使已有借用失效。 */
  bool emplace(any&& candidate) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !candidate || !this->binding_->ops.emplace ||
        !this->binding_->data.value_type(this->get_type()).same_context_type(candidate.get_type()))
      return false;
    auto* destination = this->host_.mutable_data();
    auto* candidate_data = candidate.mutable_data();
    if (!destination || !candidate_data)
      return false;
    const auto host = reinterpret_cast<std::uintptr_t>(destination);
    const auto source = reinterpret_cast<std::uintptr_t>(candidate_data);
    if (host >= source && host - source < candidate.size())
      return false;
    if (!this->binding_->ops.emplace(destination, candidate_data))
      return false;
    candidate.reset();
    return true;
  }
  /** @brief 销毁当前值；标准 optional 为空时仍成功。 */
  bool reset() const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    auto* host = this->host_.mutable_data();
    return guard && host && this->binding_ && this->binding_->ops.reset &&
           this->binding_->ops.reset(host);
  }
  [[nodiscard]] optional_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
