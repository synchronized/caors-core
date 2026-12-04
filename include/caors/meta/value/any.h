// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_VALUE_ANY_H_
#define CAORS_META_VALUE_ANY_H_

#include "caors/core/erased_storage.h"
#include "caors/memory/resource.h"
#include "caors/meta/query.h"
#include "caors/meta/value/fwd.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::meta {
namespace detail {
struct constructor_access;
class method_record;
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
   * @brief 从 C++ 值创建运行期值。
   *
   * 无显式类型名时，值会使用 `meta::resolve<T>()` 得到的 C++ 类型视图创建；该类型不要求已经注册到
   * 全局 meta 注册表。
   */
  template <typename T> [[nodiscard]] static any from(const T& source) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    static_assert(std::is_copy_constructible_v<type>, "any requires copy constructible types");
    return copy_from_raw(meta::resolve<type>(), &source);
  }

  /** @brief 使用指定资源复制 C++ 值；结果会用同一资源销毁。 */
  template <typename T>
  [[nodiscard]] static any from(const T& source, memory::memory_resource* result_resource) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    static_assert(std::is_copy_constructible_v<type>, "any requires copy constructible types");
    return copy_from_raw(meta::resolve<type>(), &source, result_resource);
  }

  /** @brief 从 C++ 值和显式类型名创建运行期值；类型名必须已经注册并匹配该 C++ 类型。 */
  template <typename T> [[nodiscard]] static any from(const T& source, std::string_view name) {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    static_assert(std::is_copy_constructible_v<type>, "any requires copy constructible types");

    const meta::type registered = caors::meta::find<type>();
    if (!registered.registered() || registered.name().empty() || registered.name() != name) {
      return {};
    }

    return copy_from_raw(registered, &source);
  }

  /** @brief 按运行期类型 id 默认构造一个值。不可默认构造类型会返回无效 `any`。 */
  [[nodiscard]] static any default_construct(type_id type);

  /** @brief 按运行期类型视图默认构造一个值。不可默认构造类型会返回无效 `any`。 */
  [[nodiscard]] static any default_construct(meta::type type);

  /**
   * @brief 按运行期类型 id 用指定内存资源默认构造一个值。
   *
   * 返回的 `any`
   * 按原生值初始化规则构造对象，支持分配器的类型接收指定资源。
   */
  [[nodiscard]] static any default_construct(type_id type,
                                             memory::memory_resource* result_resource);

  /**
   * @brief 按运行期类型视图用指定内存资源默认构造一个值。
   *
   * `type` 可以是已注册类型，也可以是 `meta::resolve<T>()` 返回的未注册 C++ 类型视图。
   */
  [[nodiscard]] static any default_construct(meta::type type,
                                             memory::memory_resource* result_resource);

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
  [[nodiscard]] any clone(memory_resource* resource = nullptr) const;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
  [[nodiscard]] meta::type get_type() const noexcept;
  [[nodiscard]] const void* data() const noexcept;
  [[nodiscard]] void* mutable_data() noexcept;
  [[nodiscard]] any_ref ref() &;
  [[nodiscard]] any_ref ref() const&;
  any_ref ref() const&& = delete;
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
    return valid() && get_type().id() == runtime_type_of<type>() && size() == sizeof(type) &&
           alignment() == alignof(type);
  }

  /** @brief 判断两个运行期值是否具有相同 C++ 类型。 */
  [[nodiscard]] bool matches_type(const any& other) const noexcept;

  /** @brief 按指定类型获取只读指针。 */
  template <typename T>
  [[nodiscard]] const std::remove_cv_t<std::remove_reference_t<T>>* try_get() const noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    if (!matches_type<type>()) {
      return nullptr;
    }

    return static_cast<const type*>(data());
  }

  /** @brief 按指定类型获取可写指针。 */
  template <typename T>
  [[nodiscard]] std::remove_cv_t<std::remove_reference_t<T>>* try_get_mutable() noexcept {
    using type = std::remove_cv_t<std::remove_reference_t<T>>;
    if (!matches_type<type>()) {
      return nullptr;
    }

    return static_cast<type*>(mutable_data());
  }

  /** @brief 精确访问所拥有的对象。返回指针随拥有值移动、替换或销毁而失效。 */
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] T* try_cast() & noexcept {
    return try_get_mutable<T>();
  }
  template <typename T>
    requires(std::is_object_v<T> && !std::is_volatile_v<T>)
  [[nodiscard]] const T* try_cast() const& noexcept {
    return try_get<T>();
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
  friend any_ref;
  friend struct detail::constructor_access;
  friend class detail::method_record;

  explicit any(meta::type type, memory_resource* resource) noexcept
      : type_(type), storage_(resource ? *resource : base::default_resource()) {}
  bool try_set_raw(const void* source);
  meta::type type_{};
  core::erased_storage storage_;
  // 自定义资源工厂可以返回使用专用释放回调的对象，storage_ 持有其所有者。
  void* factory_object_ = nullptr;
};

void swap(any& lhs, any& rhs) noexcept;

} // namespace caors::meta

namespace caors {

using meta::any;

} // namespace caors

#endif
