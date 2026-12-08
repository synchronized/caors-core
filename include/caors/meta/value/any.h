// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/resource.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/resolve.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any_ref_fwd.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {
namespace detail {
struct any_construction;
struct construction_data;
class method_parameters;
}

/** @brief 独占运行期 C++ 对象。移动转移所有权，显式 clone 复制可复制的对象。 */
class CAORS_API any final {
public:
  any() noexcept = default;
  ~any();

  any(const any&) = delete;
  any(any&& other) noexcept;
  any& operator=(const any&) = delete;
  any& operator=(any&& other) noexcept;

  /**
   * @brief 从原始地址复制构造运行期值。
   *
   * 调用方必须保证 `source` 指向与 `type` 匹配的有效对象；类型不可复制或地址为空时返回无效
   * `any`。
   */
  [[nodiscard]] static any copy_from_raw(meta::type type, const void* source);

  /** @brief 使用指定资源从原始地址复制构造运行期值。 */
  [[nodiscard]] static any copy_from_raw(meta::type type, const void* source,
                                         memory::memory_resource* result_resource);

  /** @brief 复制到指定资源。类型不可复制时返回空值，源对象保持有效。 */
  [[nodiscard]] any clone(caors::memory::memory_resource* resource = nullptr) const;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept;
  /** @brief 借用原生地址。拥有者须为左值，且在使用地址期间保持有效。 */
  [[nodiscard]] void* data() & noexcept;
  [[nodiscard]] const void* data() const& noexcept;
  const void* data() const&& = delete;
  /** @brief 借用拥有的对象，宿主的 const 性决定返回权限。 */
  [[nodiscard]] any_ref borrow() &;
  [[nodiscard]] const_any_ref borrow() const&;
  [[nodiscard]] const_any_ref borrow_const() const&;
  const_any_ref borrow() const&& = delete;
  const_any_ref borrow_const() const&& = delete;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] std::size_t alignment() const noexcept;

  /** @brief 清空当前值。 */
  void reset() noexcept;

  /** @brief 交换两个运行期值。 */
  void swap(any& other) noexcept;

  /** @brief 判断当前值是否匹配指定 C++ 类型。 */
  template <typename T> [[nodiscard]] bool matches_type() const noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    return valid() && get_type().id() == type_id_of<type>() && size() == sizeof(type) &&
           alignment() == alignof(type);
  }

  /** @brief 判断两个运行期值是否具有相同 C++ 类型。 */
  [[nodiscard]] bool matches_type(const any& other) const noexcept;

  /** @brief 精确访问所拥有的对象。返回指针随拥有值移动、替换或销毁而失效。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] T* try_cast() & noexcept {
    return matches_type<T>() ? static_cast<T*>(data()) : nullptr;
  }
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] const T* try_cast() const& noexcept {
    return matches_type<T>() ? static_cast<const T*>(data()) : nullptr;
  }
  template <typename T> const T* try_cast() const&& = delete;

  /** @brief 从同类型 C++ 值写入当前值。 */
  template <typename T> bool try_set(const T& source) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    if (!matches_type<type>()) {
      return false;
    }
    return try_set_raw(&source);
  }

  /** @brief 从同类型运行期值写入当前值。 */
  bool try_set(const any& source);

private:
  template <typename T, typename... Args>
  friend any make_any(std::allocator_arg_t, memory::memory_resource*, Args&&...);
  friend CAORS_API any make_any(std::allocator_arg_t, memory::memory_resource*, meta::type);
  friend struct detail::construction_data;
  friend any_ref;
  friend struct detail::any_construction;
  friend class detail::method_parameters;

  explicit any(meta::type type, caors::memory::memory_resource* resource) noexcept
      : type_(type), storage_(resource ? *resource : memory::default_resource()) {}
  template <typename T, typename... Args>
  static any emplace(meta::type native, memory::memory_resource* resource, Args&&... args) {
    const auto* ops = native.storage_ops();
    if (!ops || ops->size != sizeof(T) || ops->alignment != alignof(T))
      return {};
    any candidate(native, resource);
    candidate.storage_.emplace_erased(*ops, [&](void* dest) {
      detail::construct_with_resource(static_cast<T*>(dest), candidate.storage_.resource(),
                                      std::forward<Args>(args)...);
      return true;
    });
    return candidate;
  }

  bool try_set_raw(const void* source);
  meta::type type_{};
  core::erased_storage storage_;
  // 自定义资源工厂可以返回使用专用释放回调的对象，storage_ 持有其所有者。
  void* factory_object_ = nullptr;
};

/** @brief 按运行期类型做值初始化，保留其注册代。类型无效或无法值初始化时返回空 any。 */
[[nodiscard]] CAORS_API any make_any(std::allocator_arg_t, memory::memory_resource* resource,
                                     meta::type native);

/** @brief 使用默认资源按运行期类型做值初始化。 */
[[nodiscard]] inline any make_any(meta::type native) {
  return meta::make_any(std::allocator_arg, nullptr, native);
}

/** @brief 用指定资源原位构造原生 T。资源须活过结果，空指针选择默认资源。构造异常原样传播。 */
template <typename T, typename... Args>
[[nodiscard]] any make_any(std::allocator_arg_t, memory::memory_resource* resource,
                           Args&&... args) {
  static_assert(std::is_object_v<T> && std::is_same_v<T, std::remove_cv_t<T>>);
  if constexpr (std::is_array_v<T>) {
    static_assert(std::is_bounded_array_v<T> && sizeof...(Args) == 0);
    return meta::make_any(std::allocator_arg, resource, meta::resolve<T>());
  } else {
    return any::emplace<T>(meta::resolve<T>(), resource, std::forward<Args>(args)...);
  }
}

/** @brief 使用默认资源原位构造 T，无实参时做值初始化。 */
template <typename T> [[nodiscard]] any make_any() {
  return meta::make_any<T>(std::allocator_arg, nullptr);
}

/** @brief 把实参转发给 T，指针实参也作为构造参数传递。 */
template <typename T, typename First, typename... Rest>
  requires(!std::is_same_v<std::remove_cvref_t<First>, std::allocator_arg_t>)
[[nodiscard]] any make_any(First&& first, Rest&&... rest) {
  return meta::make_any<T>(std::allocator_arg, nullptr, std::forward<First>(first),
                           std::forward<Rest>(rest)...);
}

void swap(any& lhs, any& rhs) noexcept;

} // namespace caors::meta

namespace caors {

using meta::any;

} // namespace caors
