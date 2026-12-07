// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/type_id.h"
#include "caors/memory/heap/heap.h"

#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::core {

namespace detail {
struct owned_object_access;
template <typename View, typename Actual, typename... Args>
concept owned_object_constructible =
    std::is_object_v<View> && !std::is_array_v<Actual> &&
    std::same_as<Actual, std::remove_cv_t<Actual>> && std::convertible_to<Actual*, View*> &&
    std::constructible_from<Actual, Args...>;
} // namespace detail

/**
 * @brief 独占固定堆中的完整对象，通过 T 访问。移动句柄保留对象地址。
 *
 * 支持多重继承和非虚基类析构。借用指针在对象销毁前有效，构造具体类型的模块须保持加载。
 */
template <typename T> class owned_object final {
public:
  owned_object() noexcept = default;
  owned_object(const owned_object&) = delete;
  owned_object& operator=(const owned_object&) = delete;
  owned_object(owned_object&&) noexcept = default;
  owned_object& operator=(owned_object&&) noexcept = default;

  /** @brief 返回经过基类地址调整的借用指针，空句柄返回空指针。 */
  [[nodiscard]] T* get() const noexcept { return object_ ? view_ : nullptr; }
  /** @brief 判断是否拥有对象。 */
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(object_); }
  /** @brief 访问对象，要求句柄非空。 */
  [[nodiscard]] T* operator->() const noexcept { return get(); }
  /** @brief 取得对象引用，要求句柄非空。 */
  [[nodiscard]] T& operator*() const noexcept { return *get(); }
  /** @brief 销毁完整对象并使所有借用失效。 */
  void reset() noexcept {
    object_.reset();
    view_ = nullptr;
  }

private:
  friend struct detail::owned_object_access;
  template <typename View, typename Actual, typename... Args>
    requires detail::owned_object_constructible<View, Actual, Args...>
  friend owned_object<View> make_owned_as(Args&&... args);

  using destroy_fn = void (*)(void*) noexcept;
  owned_object(void* address, T* view, identity::type_id actual, destroy_fn destroy) noexcept
      : object_(address, destroy), view_(view), actual_(actual) {}

  std::unique_ptr<void, destroy_fn> object_{nullptr, nullptr};
  T* view_ = nullptr;
  identity::type_id actual_{};
};

namespace detail {
// 反射必须把完整对象地址与实际类型一同使用，不得从调整后的基类指针推测地址。
struct owned_object_access {
  template <typename T> static identity::type_id dynamic_id(const owned_object<T>& owner) noexcept {
    return owner ? owner.actual_ : identity::type_id{};
  }
  template <typename T> static const void* address(const owned_object<T>& owner) noexcept {
    return owner.object_.get();
  }
  template <typename T>
    requires(!std::is_const_v<T>)
  static void* address(owned_object<T>& owner) noexcept {
    return owner.object_.get();
  }
};
} // namespace detail

/** @brief 在固定堆原位构造 Actual 并提供 View 视图。构造失败时归还存储。 */
template <typename View, typename Actual, typename... Args>
  requires detail::owned_object_constructible<View, Actual, Args...>
[[nodiscard]] owned_object<View> make_owned_as(Args&&... args) {
  auto* object = memory::heap_create<Actual>({}, std::forward<Args>(args)...);
  return {object, static_cast<View*>(object), type_id_of<Actual>(),
          [](void* address) noexcept { memory::heap_destroy(static_cast<Actual*>(address)); }};
}

/** @brief 在固定堆原位构造 T，返回独占句柄。T 可以不可移动。 */
template <typename T, typename... Args>
  requires detail::owned_object_constructible<T, std::remove_cv_t<T>, Args...>
[[nodiscard]] owned_object<T> make_owned(Args&&... args) {
  return make_owned_as<T, std::remove_cv_t<T>>(std::forward<Args>(args)...);
}

} // namespace caors::core
