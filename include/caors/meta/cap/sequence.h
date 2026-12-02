// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_H_
#define CAORS_META_CAP_SEQUENCE_H_

#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/value/value_ref.h"

namespace caors::meta::cap {
/** @brief 序列的类型级查询，绑定宿主前即可取得本代元素描述。 */
class sequence_facade final : public type_capability_base<sequence> {
  friend class meta::type;
  using type_capability_base<sequence>::type_capability_base;

public:
  sequence_facade() = default;
  [[nodiscard]] meta::type element_type() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.element_type(owner_) : meta::type{};
  }
  [[nodiscard]] bool owns_elements() const noexcept {
    return valid() && binding_->data.owns_elements;
  }
  [[nodiscard]] bool complete_coverage() const noexcept {
    return valid() && binding_->data.complete_coverage;
  }
  /** @brief 本代支持增加和删除元素。带身份序列须经身份视图插入。 */
  [[nodiscard]] bool resizable() const noexcept {
    if (!valid() || !binding_->ops.erase)
      return false;
    auto* identity = meta::detail::selected_binding<sequence_identity>(owner_);
    return identity ? identity->ops.insert != nullptr : binding_->ops.insert != nullptr;
  }
  /** @brief 是否能在保持长度的情况下移动已有元素。 */
  [[nodiscard]] bool reorderable() const noexcept { return valid() && binding_->ops.move; }
  [[nodiscard]] std::size_t fixed_extent() const noexcept {
    return valid() ? binding_->data.fixed_extent : dynamic_sequence_size;
  }
};

/** @brief 绑定到真实宿主的序列视图。位置在每次操作时按下标重新定位。 */
template <cap::access A> class sequence_view final : public type_capability_view_base<sequence, A> {
  friend class type_capability_base<sequence>;
  template <cap::access> friend class sequence_view;
  using base = type_capability_view_base<sequence, A>;
  sequence_view(any_ref host, const capability_binding<sequence>* binding) noexcept
      : sequence_view(host, binding,
                      meta::detail::selected_binding<sequence_identity>(host.get_type()) !=
                          nullptr) {}
  sequence_view(any_ref host, const capability_binding<sequence>* binding, bool identified) noexcept
      : base(std::move(host), binding), identified_(identified) {}
  bool identified_ = false;

public:
  sequence_view() = default;
  [[nodiscard]] std::size_t size() const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() ? this->binding_->ops.size(this->data()) : 0;
  }
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> at(std::size_t index) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    if (!this->valid())
      return {};
    return ref::bound_element(this->host_, this->binding_, nullptr, index, {});
  }
  /** @brief 在 index 前安装同代同类型候选。成功才清空候选，原生操作抛出的异常向上传播。 */
  [[nodiscard]] bool insert(std::size_t index, any&& value) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || identified_ || !this->binding_->ops.insert || index > size() ||
        !this->binding_->data.element_type(this->get_type()).same_context_type(value.get_type()))
      return false;
    const auto host = reinterpret_cast<std::uintptr_t>(this->data());
    const auto start = reinterpret_cast<std::uintptr_t>(value.data());
    if (host >= start && host - start < value.size())
      return false;
    if (!this->binding_->ops.insert(this->host_.mutable_data(), index, value.mutable_data()))
      return false;
    value.reset();
    return true;
  }

  /** @brief 删除指定元素。越界或适配器缺少删除操作时返回 false。 */
  [[nodiscard]] bool erase(std::size_t index) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() && this->binding_->ops.erase && index < size() &&
           this->binding_->ops.erase(this->host_.mutable_data(), index);
  }

  /** @brief 将 from 移动到最终下标 to。两个下标均须指向现有元素。 */
  [[nodiscard]] bool move(std::size_t from, std::size_t to) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !this->binding_->ops.move)
      return false;
    const auto count = size();
    return from < count && to < count &&
           (from == to || this->binding_->ops.move(this->host_.mutable_data(), from, to));
  }
  [[nodiscard]] sequence_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_, identified_};
  }
};
} // namespace caors::meta::cap

#endif
