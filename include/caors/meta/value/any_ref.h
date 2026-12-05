// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/access.h"
#include "caors/meta/value/any.h"

namespace caors::meta {

class registry_ref;

namespace detail {
struct any_ref_access;
}

/** @brief 借用原生左值。对象和注册代须活过句柄。权限由对象决定，复制句柄不会提升权限。 */
template <cap::access A> class basic_any_ref final {
  static constexpr bool mutable_access = A == cap::access::read_write;
  using pointer = std::conditional_t<mutable_access, void*, const void*>;
  friend struct detail::any_ref_access;

public:
  basic_any_ref() noexcept = default;
  /** @brief 将可写借用降为只读借用。 */
  template <cap::access Other>
    requires(!mutable_access && Other == cap::access::read_write)
  basic_any_ref(basic_any_ref<Other> source) noexcept
      : type_(source.get_type()), data_(source.data()) {}

  [[nodiscard]] const_any_ref as_const() const noexcept { return *this; }
  [[nodiscard]] bool valid() const noexcept { return data_ != nullptr; }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return type_; }
  [[nodiscard]] pointer data() const noexcept { return data_; }
  [[nodiscard]] std::size_t size() const noexcept { return type_.size(); }
  [[nodiscard]] std::size_t alignment() const noexcept { return type_.alignment(); }
  [[nodiscard]] bool writable() const noexcept { return mutable_access && valid(); }
  [[nodiscard]] bool assignable() const noexcept {
    const auto* ops = type_.native_ops();
    return writable() && ops && ops->copy_assign;
  }

  template <typename C, cap::access Mode = cap::access::read_only>
    requires((mutable_access || Mode == cap::access::read_only) &&
             requires { typename C::template view_type<Mode>; })
  [[nodiscard]] auto capability() const {
    return get_type().template capability<C>().template bind<Mode>(*this);
  }

  template <typename T> [[nodiscard]] bool matches_type() const noexcept {
    using type = std::remove_cvref_t<T>;
    return valid() && type_.id() == type_id_of<type>() && size() == sizeof(type) &&
           alignment() == alignof(type);
  }
  [[nodiscard]] bool matches_type(const_any_ref source) const noexcept {
    return valid() && source && type_.id() == source.get_type().id() && size() == source.size() &&
           alignment() == source.alignment();
  }
  [[nodiscard]] bool matches_type(const any& source) const noexcept {
    return matches_type(source.borrow());
  }

  /** @brief 精确类型匹配后返回地址，保留句柄和 T 的只读权限。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] auto try_cast() const noexcept -> std::conditional_t<mutable_access, T*, const T*> {
    using result = std::conditional_t<mutable_access, T*, const T*>;
    return matches_type<T>() ? static_cast<result>(data_) : nullptr;
  }
  template <typename T> [[nodiscard]] auto try_get() const noexcept {
    return try_cast<const std::remove_cvref_t<T>>();
  }
  template <typename T>
    requires mutable_access
  [[nodiscard]] auto try_get_mutable() const noexcept {
    return try_cast<std::remove_cvref_t<T>>();
  }

  template <typename T>
    requires mutable_access
  bool try_set(const T& source) const {
    return matches_type<T>() && assignable() && type_.native_ops()->copy_assign(data_, &source);
  }
  template <cap::access Other>
    requires mutable_access
  bool try_set(const basic_any_ref<Other>& source) const {
    return matches_type(source) && assignable() &&
           type_.native_ops()->copy_assign(data_, source.data());
  }
  bool try_set(const any& source) const
    requires mutable_access
  {
    return try_set(source.borrow());
  }
  [[nodiscard]] any to_any() const { return any::copy_from_raw(type_, data_); }

private:
  basic_any_ref(meta::type native, pointer data) noexcept : type_(native), data_(data) {}
  meta::type type_{};
  pointer data_{};
};

namespace detail {
/** @brief 已擦除地址的内部入口。指针类型决定借用权限。 */
struct any_ref_access final {
  template <typename T> [[nodiscard]] static auto from_erased(meta::type native, T* data) noexcept {
    using ref = std::conditional_t<std::is_const_v<T>, const_any_ref, any_ref>;
    return native && data ? ref{native, data} : ref{};
  }
};
} // namespace detail

/** @brief 在指定类型上下文借用原生左值，保留其 const 权限。 */
template <typename T>
  requires(!std::is_volatile_v<T> && !std::same_as<std::remove_const_t<T>, any_ref> &&
           !std::same_as<std::remove_const_t<T>, const_any_ref> &&
           !std::same_as<std::remove_const_t<T>, any>)
[[nodiscard]] auto make_any_ref(meta::type native, T& value) noexcept {
  using ref = std::conditional_t<std::is_const_v<T>, const_any_ref, any_ref>;
  if (!native || native.id() != type_id_of<std::remove_const_t<T>>() ||
      native.size() != sizeof(T) || native.alignment() != alignof(T))
    return ref{};
  return detail::any_ref_access::from_erased(native, std::addressof(value));
}
template <typename T>
  requires requires(meta::type t, T& v) { make_any_ref(t, v); }
[[nodiscard]] auto make_any_ref(T& value) {
  return make_any_ref(meta::resolve<std::remove_const_t<T>>(), value);
}

template <typename T> void make_any_ref(const T&&) = delete;
template <typename T> void make_any_ref(meta::type, const T&&) = delete;

/** @brief 在目标注册代重新借用同一对象，保留原引用的读写权限。对象和目标代须活过结果。 */
[[nodiscard]] CAORS_API any_ref make_any_ref(const registry_ref& target, any_ref source);
/** @brief 在目标注册代重新借用只读对象。源引用或目标代为空时返回空借用。 */
[[nodiscard]] CAORS_API const_any_ref make_any_ref(const registry_ref& target, const_any_ref source);

} // namespace caors::meta

namespace caors {

using meta::any_ref;
using meta::const_any_ref;

} // namespace caors
