// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_VARIANT_H_
#define CAORS_META_CAP_VARIANT_H_

#include "caors/meta/cap/type_capability_base.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/cap/variant/contract.h"
#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/value_ref.h"
namespace caors::meta::cap {
/** @brief 查询所有候选的注册代类型；同类型的不同分支各占一个下标。 */
class variant_facade final : public type_capability_base<variant> {
  friend class meta::type;
  variant_facade(meta::type owner, const capability_binding<variant>* b) noexcept
      : type_capability_base(owner, b) {
    const meta::detail::layer_call_guard guard{owner};
    if (!guard) {
      binding_ = nullptr;
      return;
    }
    if (b)
      for (std::size_t i = 0; i < b->data.count; ++i) {
        const auto t = b->data.alternative_type(owner, i);
        if (!t || meta::detail::type_access::registry_of(t) !=
                      meta::detail::type_access::registry_of(owner)) {
          binding_ = nullptr;
          break;
        }
      }
  }

public:
  variant_facade() = default;
  [[nodiscard]] std::size_t alternative_count() const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() ? binding_->data.count : 0;
  }
  [[nodiscard]] meta::type alternative_type(std::size_t i) const noexcept {
    const meta::detail::layer_call_guard guard{owner_};
    return guard && valid() && i < binding_->data.count ? binding_->data.alternative_type(owner_, i)
                                                        : meta::type{};
  }
};
/** @brief 绑定到分支宿主的视图。切换或重建分支会使原元素的借用失效。 */
template <cap::access A> class variant_view final : public type_capability_view_base<variant, A> {
  template <cap::access> friend class variant_view;
  friend class type_capability_base<variant>;
  using base = type_capability_view_base<variant, A>;
  variant_view(any_ref host, const capability_binding<variant>* b) : base(std::move(host), b) {}

public:
  variant_view() = default;
  [[nodiscard]] std::optional<std::size_t> index() const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid())
      return {};
    auto i = this->binding_->ops.index(this->data());
    return i && *i < this->binding_->data.count ? i : std::nullopt;
  }
  /** @brief 创建指定分支的位置，分支未激活时位置暂不可用。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> alternative(std::size_t i) const {
    using ref = basic_value_ref<A == cap::access::read_write>;
    return ref::bound_variant(this->host_, this->binding_, i);
  }
  /** @brief 固定当前下标，valueless 返回无效位置。 */
  [[nodiscard]] basic_value_ref<A == cap::access::read_write> value() const {
    auto i = index();
    return i ? alternative(*i) : basic_value_ref<A == cap::access::read_write>{};
  }
  /** @brief 按下标安装同代同类型候选，即使分支相同也会重建。 */
  bool emplace(std::size_t i, any&& candidate) const
    requires(A == cap::access::read_write)
  {
    const meta::detail::layer_call_guard guard{this->get_type()};
    if (!guard || !this->valid() || !candidate || !this->binding_->ops.emplace ||
        i >= this->binding_->data.count ||
        !this->binding_->data.alternative_type(this->get_type(), i)
             .same_context_type(candidate.get_type()))
      return false;
    const auto host = reinterpret_cast<std::uintptr_t>(this->data());
    const auto source = reinterpret_cast<std::uintptr_t>(candidate.data());
    if (host >= source && host - source < candidate.size())
      return false;
    if (!this->binding_->ops.emplace(this->host_.mutable_data(), i, candidate.mutable_data()))
      return false;
    candidate.reset();
    return true;
  }
  [[nodiscard]] variant_view<cap::access::read_only> as_const() const {
    return {this->host_, this->binding_};
  }
};
} // namespace caors::meta::cap

#endif
