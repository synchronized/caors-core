// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_ANY_REF_H_
#define CAORS_META_VALUE_ANY_REF_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/value/any.h"

namespace caors::meta {

namespace detail {
struct any_ref_access;
}

/**
 * @brief 运行期 C++ 类型引用。
 *
 * `any_ref` 不拥有对象，只保存外部对象地址和运行期类型信息。调用方必须保证被引用对象在
 * `any_ref` 使用期间仍然存活；可写引用只能从非 const 对象或可写属性创建。
 */
template <> class CAORS_API basic_any_ref<cap::access::read_write> final {
public:
  basic_any_ref() noexcept = default;

  /** @brief 从可写 C++ 对象创建引用。 */
  template <typename T> [[nodiscard]] static any_ref from(T& source) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    return from(meta::resolve<type>(), std::addressof(source));
  }

  /** @brief 从可写 C++ 对象和显式类型名创建引用；类型名必须已经注册并匹配该 C++ 类型。 */
  template <typename T> [[nodiscard]] static any_ref from(T& source, std::string_view name) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    const meta::type registered = caors::meta::find<type>();
    if (!registered.registered() || registered.name().empty() || registered.name() != name) {
      return {};
    }

    return from(registered, std::addressof(source));
  }

  /** @brief 从只读 C++ 对象创建引用。 */
  template <typename T> [[nodiscard]] static const_any_ref from_const(T& source);
  template <typename T>
  [[nodiscard]] static const_any_ref from_const(T& source, std::string_view name);
  template <typename T> static const_any_ref from_const(const T&&) = delete;
  template <typename T> static const_any_ref from_const(const T&&, std::string_view) = delete;
  [[nodiscard]] const_any_ref as_const() const noexcept;

  /**
   * @brief 从显式运行期类型和已知 C++ 类型地址创建引用。
   *
   * `runtime_type` 必须与 `T` 的类型 ID、大小和对齐一致。引用的可写性由 `T` 的 const
   * 修饰自动推导；空地址、volatile 类型或类型不匹配时返回无效引用。
   */
  template <typename T>
  [[nodiscard]] static any_ref from(meta::type runtime_type, T* source) noexcept {
    using value_type = std::remove_cv_t<T>;
    static_assert(!std::is_void_v<value_type>, "any_ref cannot reference void");

    if constexpr (std::is_volatile_v<T>) {
      return {};
    } else {
      if (source == nullptr || !runtime_type ||
          runtime_type.id() != runtime_type_of<value_type>() ||
          runtime_type.size() != sizeof(value_type) ||
          runtime_type.alignment() != alignof(value_type)) {
        return {};
      }

      return from_erased(runtime_type, source, !std::is_const_v<T>);
    }
  }

  /** @brief 取得对象的协议视图。动态权限的 any_ref 默认绑定只读视图，可显式请求可写。 */
  template <typename C, cap::access A = cap::access::read_only>
    requires requires { typename C::template view_type<A>; }
  [[nodiscard]] auto capability() const {
    return get_type().template capability<C>().template bind<A>(*this);
  }

  [[nodiscard]] bool valid() const noexcept;

  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] meta::type get_type() const noexcept;
  [[nodiscard]] const void* data() const noexcept;
  [[nodiscard]] void* mutable_data() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] std::size_t alignment() const noexcept;
  [[nodiscard]] bool writable() const noexcept;
  [[nodiscard]] bool assignable() const noexcept;

  /**
   * @brief 查询并绑定运行期实例能力。
   *
   * 传入旧接口的类型级 capability facade；返回类型由
   * `capability_view_traits` 决定，通常是绑定到当前对象的实例 view。
   */
  template <typename Capability>
  [[nodiscard]] auto get_capability() const -> typename meta::capability_view_traits<
      std::remove_cv_t<std::remove_reference_t<Capability>>>::result_type {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    using traits_type = meta::capability_view_traits<capability_type>;
    static_assert(traits_type::supported, "Unsupported CAORS capability view");
    return traits_type::bind(*this);
  }

  /** @brief 判断当前引用是否匹配指定 C++ 类型。 */
  template <typename T> [[nodiscard]] bool matches_type() const noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    return valid() && get_type().id() == runtime_type_of<type>() && size() == sizeof(type) &&
           alignment() == alignof(type);
  }

  /** @brief 判断两个运行期值是否具有相同 C++ 类型。 */
  [[nodiscard]] bool matches_type(const any& other) const noexcept;

  /** @brief 判断两个运行期引用是否具有相同 C++ 类型。 */
  [[nodiscard]] bool matches_type(const any_ref& other) const noexcept;

  /** @brief 按指定类型获取只读指针。 */
  template <typename T>
  [[nodiscard]] const std::remove_cv_t<std::remove_reference_t<T>>* try_get() const noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    if (!matches_type<type>()) {
      return nullptr;
    }

    return static_cast<const type*>(data_);
  }

  /** @brief 按指定类型获取可写指针。 */
  template <typename T>
  [[nodiscard]] std::remove_cv_t<std::remove_reference_t<T>>* try_get_mutable() const noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    if (!matches_type<type>() || !writable_) {
      return nullptr;
    }

    return static_cast<type*>(const_cast<void*>(data_));
  }

  /** @brief 精确借用原生对象。动态只读的旧句柄只能取得 const 指针。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] T* try_cast() const noexcept {
    if constexpr (std::is_const_v<T>)
      return try_get<T>();
    else
      return try_get_mutable<T>();
  }

  /** @brief 从同类型 C++ 值写入当前引用指向的对象。 */
  template <typename T> bool try_set(const T& source) const {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    const meta::value_storage_ops* storage = type_.get_raw_ops<meta::value_storage_ops>();
    if (!matches_type<type>() || !writable_ || storage == nullptr ||
        storage->ops.assign == nullptr) {
      return false;
    }

    return storage->ops.assign(const_cast<void*>(data_), &source);
  }

  /** @brief 从同类型运行期值写入当前引用指向的对象。 */
  bool try_set(const any& source) const;

  /** @brief 从同类型运行期引用写入当前引用指向的对象。 */
  bool try_set(const any_ref& source) const;
  /** @brief 从只读宿主复制同类型的值。 */
  bool try_set(const const_any_ref& source) const;

  /** @brief 尝试复制引用指向的对象。不可拷贝对象会返回无效 `any`。 */
  [[nodiscard]] any to_any() const;

private:
  friend const_any_ref;
  friend struct detail::any_ref_access;
  friend class any;
  friend class pair_view;
  friend class tuple_view;

  [[nodiscard]] static any_ref from_erased(meta::type type, const void* data,
                                           bool writable) noexcept;

  meta::type type_{};
  const void* data_ = nullptr;
  bool writable_ = false;
};

/** @brief 原生对象的浅只读借用。宿主和所属注册代须活过句柄。 */
template <> class basic_any_ref<cap::access::read_only> final {
public:
  basic_any_ref() noexcept = default;
  basic_any_ref(any_ref source) noexcept : ref_(std::move(source)) { ref_.writable_ = false; }
  [[nodiscard]] bool valid() const noexcept { return ref_.valid(); }
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept { return ref_.get_type(); }
  [[nodiscard]] const void* data() const noexcept { return ref_.data(); }
  [[nodiscard]] static constexpr bool writable() noexcept { return false; }
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] const T* try_cast() const noexcept {
    return ref_.try_get<T>();
  }
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] const T* try_get() const noexcept {
    return try_cast<T>();
  }
  [[nodiscard]] any to_any() const { return ref_.to_any(); }
  template <typename C, cap::access A = cap::access::read_only>
    requires(A == cap::access::read_only && requires { typename C::template view_type<A>; })
  [[nodiscard]] auto capability() const {
    return ref_.template capability<C, A>();
  }

private:
  friend struct detail::any_ref_access;
  any_ref ref_{};
};

inline const_any_ref any_ref::as_const() const noexcept { return *this; }
template <typename T> const_any_ref any_ref::from_const(T& source) {
  return any_ref::from(source).as_const();
}
template <typename T> const_any_ref any_ref::from_const(T& source, std::string_view name) {
  return any_ref::from(source, name).as_const();
}
inline any_ref any::borrow() & { return ref(); }
inline const_any_ref any::borrow() const& { return ref(); }
inline const_any_ref any::borrow_const() const& { return borrow(); }

/** @brief 在指定类型上下文借用原生左值，保留其 const 权限。 */
template <typename T>
  requires(!std::is_volatile_v<T> && !std::same_as<std::remove_const_t<T>, any_ref> &&
           !std::same_as<std::remove_const_t<T>, const_any_ref> &&
           !std::same_as<std::remove_const_t<T>, any>)
[[nodiscard]] auto make_any_ref(meta::type native, T& value) noexcept {
  auto ref = any_ref::from(native, std::addressof(value));
  if constexpr (std::is_const_v<T>)
    return ref.as_const();
  else
    return ref;
}
template <typename T>
  requires requires(meta::type t, T& v) { make_any_ref(t, v); }
[[nodiscard]] auto make_any_ref(T& value) {
  return make_any_ref(meta::resolve<std::remove_const_t<T>>(), value);
}

template <typename T> void make_any_ref(const T&&) = delete;
template <typename T> void make_any_ref(meta::type, const T&&) = delete;

namespace detail {

/** @brief 为内部完全擦除流程提供 any_ref 构造入口。 */
struct any_ref_access final {
  /** @brief 旧接口使用动态权限；返回的句柄只能读取。 */
  [[nodiscard]] static any_ref read_only(const_any_ref source) noexcept { return source.ref_; }
  [[nodiscard]] static any_ref from_erased(meta::type type, const void* data,
                                           bool writable) noexcept {
    return any_ref::from_erased(type, data, writable);
  }
};

} // namespace detail

} // namespace caors::meta

namespace caors::meta {

template <typename Capability> [[nodiscard]] auto any::get_capability() & {
  return ref().template get_capability<Capability>();
}

template <typename Capability> [[nodiscard]] auto any::get_capability() const& {
  return ref().template get_capability<Capability>();
}

} // namespace caors::meta

namespace caors {

using meta::any_ref;
using meta::const_any_ref;

} // namespace caors

#endif
