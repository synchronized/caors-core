// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/erased_storage.h"
#include "caors/meta/cap/detail/keyed_ops.h"
#include "caors/meta/cap/type_capability_view_base.h"
#include "caors/meta/detail/call_guard.h"
#include <iterator>

namespace caors::meta::cap::detail {
template <typename Contract, access A> class keyed_view_base;

template <typename Contract> class keyed_iterator {
  template <typename, access> friend class keyed_view_base;
  static constexpr bool map = requires(typename Contract::data_type d) { d.mapped_type; };
  any_ref host_;
  const capability_binding<Contract>* binding_{};
  core::erased_storage cursor_;

  keyed_iterator(any_ref host, const capability_binding<Contract>* binding, bool end)
      : host_(std::move(host)), binding_(binding) {
    const meta::detail::layer_call_guard guard{host_.get_type()};
    if (guard && host_.valid() && binding_ && binding_->ops.iteration &&
        binding_->ops.iteration->valid_for(binding_->ops.visit))
      binding_->ops.iteration->open(cursor_, host_.data(), end);
  }

public:
  using value_type = std::conditional_t<map, std::pair<any_ref, any_ref>, any_ref>;
  using reference = value_type;
  using difference_type = std::ptrdiff_t;
  using iterator_concept = std::forward_iterator_tag;
  // 迭代代理按值返回，旧式算法按输入迭代器使用。
  using iterator_category = std::input_iterator_tag;
  using pointer = void;

  keyed_iterator() = default;
  keyed_iterator(const keyed_iterator& other) : host_(other.host_), binding_(other.binding_) {
    const meta::detail::layer_call_guard guard{host_.get_type()};
    if (guard && host_.valid() && other.cursor_.data())
      binding_->ops.iteration->copy(cursor_, other.cursor_.data());
  }
  keyed_iterator(keyed_iterator&&) noexcept = default;
  keyed_iterator& operator=(keyed_iterator other) noexcept {
    // 旧游标的析构回调属于原注册层，先释放游标再替换宿主类型句柄。
    cursor_ = std::move(other.cursor_);
    host_ = std::move(other.host_);
    binding_ = other.binding_;
    return *this;
  }

  reference operator*() const {
    const auto owner = host_.get_type();
    const meta::detail::layer_call_guard guard{owner};
    if (!guard || !host_.valid() || !cursor_.data())
      return {};
    auto [key, mapped] = binding_->ops.iteration->entry(cursor_.data());
    auto k = meta::detail::any_ref_access::from_erased(binding_->data.key_type(owner), key, false);
    if constexpr (map)
      return {k, meta::detail::any_ref_access::from_erased(binding_->data.mapped_type(owner),
                                                           mapped, false)};
    else
      return k;
  }

  keyed_iterator& operator++() {
    const meta::detail::layer_call_guard guard{host_.get_type()};
    if (guard && host_.valid() && cursor_.data())
      binding_->ops.iteration->advance(cursor_.data());
    return *this;
  }
  keyed_iterator operator++(int) {
    auto previous = *this;
    ++*this;
    return previous;
  }
  friend bool operator==(const keyed_iterator& a, const keyed_iterator& b) {
    const bool left = a.cursor_.data() && a.host_.valid();
    const bool right = b.cursor_.data() && b.host_.valid();
    if (!left || !right)
      return left == right;
    if (a.binding_ != b.binding_ || a.host_.data() != b.host_.data())
      return false;
    const meta::detail::layer_call_guard guard{a.host_.get_type()};
    return !guard || !a.host_.valid() ||
           a.binding_->ops.iteration->equal(a.cursor_.data(), b.cursor_.data());
  }
};

template <typename Contract, cap::access A>
class keyed_view_base : public type_capability_view_base<Contract, A> {
protected:
  using type_capability_view_base<Contract, A>::type_capability_view_base;

public:
  using iterator = keyed_iterator<Contract>;
  /** @brief 所选绑定能否提供跨步有效的只读迭代器。仅有同步 visit 的绑定返回 false。 */
  [[nodiscard]] bool iterable() const noexcept {
    return this->valid() && this->binding_->ops.iteration &&
           this->binding_->ops.iteration->valid_for(this->binding_->ops.visit);
  }
  /** @brief 返回首个只读借用的位置。宿主须存活，结构修改后需重新取得迭代器。 */
  [[nodiscard]] iterator begin() const { return iterator{this->host_, this->binding_, false}; }
  /** @brief 返回尾后位置；不支持迭代的绑定返回空区间，可通过 visit 访问。 */
  [[nodiscard]] iterator end() const { return iterator{this->host_, this->binding_, true}; }
  [[nodiscard]] std::size_t size() const {
    const meta::detail::layer_call_guard guard{this->get_type()};
    return guard && this->valid() ? this->binding_->ops.size(this->data()) : 0;
  }
};
} // namespace caors::meta::cap::detail
