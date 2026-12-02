// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTITY_H_
#define CAORS_META_CAP_SEQUENCE_IDENTITY_H_

#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/sequence_identity/contract.h"

namespace caors::meta::cap {
/** @brief 身份协议独立选择绑定，并验证同代宿主的顺序容器依赖。 */
class sequence_identity_facade final : public type_capability_base<sequence_identity> {
  friend class meta::type;
  using base = type_capability_base<sequence_identity>;
  sequence_identity_facade(meta::type owner, const capability_binding<sequence_identity>* binding)
      : base(owner, binding), sequence_(meta::detail::selected_binding<sequence>(owner)) {
    if (!sequence_)
      binding_ = nullptr;
  }

public:
  sequence_identity_facade() = default;
  template <cap::access A = cap::access::read_only>
  [[nodiscard]] result<sequence_identity_view<A>> bind(any_ref host) const {
    if (!valid())
      return unexpected{error{registration_errc::unsupported}};
    if (!host.valid() || !owner_.same_context_type(host.get_type()))
      return unexpected{error{registration_errc::invalid_type}};
    if constexpr (A == cap::access::read_write)
      if (!host.writable())
        return unexpected{error{registration_errc::invalid_field}};
    return sequence_identity_view<A>{std::move(host), binding_, sequence_};
  }

private:
  const capability_binding<sequence>* sequence_{};
};

template <cap::access A>
class sequence_identity_view final : public type_capability_view_base<sequence_identity, A> {
  friend class sequence_identity_facade;
  template <cap::access> friend class sequence_identity_view;
  using base = type_capability_view_base<sequence_identity, A>;
  sequence_identity_view(any_ref host, const capability_binding<sequence_identity>* binding,
                         const capability_binding<sequence>* seq)
      : base(std::move(host), binding), sequence_(seq) {}

public:
  sequence_identity_view() = default;
  [[nodiscard]] caors::base::guid identity_at(std::size_t i) const noexcept {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() ? this->binding_->ops.identity_at(this->data(), i)
                                  : caors::base::guid{};
  }
  [[nodiscard]] std::optional<std::size_t> find_index(caors::base::guid id) const noexcept {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() && id ? this->binding_->ops.find_index(this->data(), id)
                                        : std::nullopt;
  }
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> find(caors::base::guid id) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    return this->valid() && id ? ref::bound_element(this->host_, sequence_, this->binding_, 0, id)
                               : ref{};
  }
  [[nodiscard]] bool insert(std::size_t index, caors::base::guid id, any&& value) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !this->binding_->ops.insert || !id ||
        index > sequence_->ops.size(this->data()) || find_index(id) ||
        !sequence_->data.element_type(this->get_type()).same_context_type(value.get_type()))
      return false;
    const auto host = reinterpret_cast<std::uintptr_t>(this->data());
    const auto source = reinterpret_cast<std::uintptr_t>(value.data());
    if (host >= source && host - source < value.size())
      return false;
    if (!this->binding_->ops.insert(this->host_.mutable_data(), index, id, value.mutable_data()))
      return false;
    value.reset();
    return true;
  }
  [[nodiscard]] sequence_identity_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_, sequence_};
  }

private:
  const capability_binding<sequence>* sequence_{};
};
} // namespace caors::meta::cap

#endif
