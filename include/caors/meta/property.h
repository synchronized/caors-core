// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/meta/argument.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"
#include "caors/meta/value/value_ref.h"

#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>

namespace caors::meta {

/** @brief 类型级权限；具体位置还受宿主只读性约束。 */
struct property_permissions {
  bool readable{};
  /** @brief 是否允许只读借用。 */
  bool borrow_const{};
  /** @brief 是否允许可写借用，独立于赋值权限。 */
  bool borrow{};
  bool copy_write{};
  bool move_write{};
  bool has_setter{};
};

/** @brief 显式允许从可写宿主借用 getter 返回的可写左值引用。 */
struct allow_mutable_borrow {};

namespace detail {
struct property_record;
class property_access;
struct base_cast_path;
} // namespace detail

class type;

/** @brief 属性高层值写入选项。默认保持现有精确/fast path 写入行为。 */
struct property_write_options {
  /** @brief 写入失败后的显式参数转换策略。默认不额外转换。 */
  argument_conversion_policy conversion_policy = argument_conversion_policy::exact_only;
  /** @brief 允许查询来源类型注册的自定义参数转换能力。 */
  bool allow_custom_conversions = false;
};

/**
 * @brief 属性反射只读视图。
 *
 * 属性句柄借用声明记录，所属注册表须在使用句柄期间存活。
 */
class CAORS_API property final {
public:
  property() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] string_name name() const noexcept;
  /** @brief 返回声明此属性的类型。模块属性或无效属性返回空视图。 */
  [[nodiscard]] meta::type get_declaring_type() const noexcept;
  /** @brief 返回属性值的类型。 */
  [[nodiscard]] meta::type get_type() const noexcept;

  [[nodiscard]] bool writable() const noexcept;
  /** @brief 查询当前注册目标拥有的元数据。无效视图返回空集合，结果借用所属注册代。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  /** @brief 可常量初始化的标准布局、平凡可复制聚合的数据成员偏移。其他情况返回 0。 */
  [[nodiscard]] std::size_t offset() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] std::size_t alignment() const noexcept;

  /** @brief 查询当前实例属性的类型级访问权限。全局属性或不可转换的继承路径返回错误。 */
  [[nodiscard]] result<property_permissions> permissions() const noexcept;

  /** @brief 绑定本代宿主上的实例属性，支持继承。宿主不匹配时返回空位置。
   * 位置借用宿主和注册表，两者须在使用位置期间存活。
   */
  [[nodiscard]] value_ref bind(any_ref host) const;
  /** @brief 从只读宿主取得只读属性位置。 */
  [[nodiscard]] const_value_ref bind(const_any_ref host) const;

  /** @brief 获取实例属性值的精确 C++ 拷贝。 */
  [[nodiscard]] any get_any(const const_any_ref& object) const;

  /** @brief 获取全局属性值的精确 C++ 拷贝。成员属性会返回无效 `any`。 */
  [[nodiscard]] any get_any() const;

  /** @brief 获取实例属性的可写借用。属性仅可读或不允许直接写入时返回空。 */
  [[nodiscard]] any_ref get_ref(const any_ref& object) const;
  /** @brief 从只读宿主读取属性。 */
  [[nodiscard]] const_any_ref get_ref(const const_any_ref& object) const;

  /**
   * @brief 直接从属性声明类的子对象地址借用属性，跳过宿主类型检查和继承转换。
   *
   * 调用方须保证地址正确，并在借用期间保持对象、注册代和登记代码有效。
   * 全局属性可传入空地址。属性无效或不支持对应借用时返回空引用。
   */
  [[nodiscard]] const_any_ref get_ref_unchecked(const void* object) const;

  /** @brief 同只读重载，仅在属性允许可写借用时返回有效引用。 */
  [[nodiscard]] any_ref get_ref_unchecked(void* object) const;

  /** @brief 获取全局属性值的只读运行期引用。成员属性会返回无效引用。 */
  [[nodiscard]] const_any_ref get_ref() const;

  /** @brief 从精确 C++ 运行期值写入实例属性。 */
  bool try_set_any(const any_ref& object, const any& source,
                   property_write_options options = {}) const;

  /** @brief 从精确 C++ 运行期值写入全局属性。成员属性会返回 false。 */
  bool try_set_any(const any& source, property_write_options options = {}) const;

  /** @brief 按指定类型读取实例属性值。 */
  template <typename Property, cap::access A>
  [[nodiscard]] std::optional<std::remove_cv_t<std::remove_reference_t<Property>>>
  try_get(const basic_any_ref<A>& object) const {
    using property_type = std::remove_cv_t<std::remove_reference_t<Property>>;
    static_assert(std::is_copy_constructible_v<property_type>,
                  "Reflected property values must be copy constructible");

    const auto ref = get_ref(object.as_const());
    const property_type* value = ref.template try_cast<const property_type>();
    if (value == nullptr) {
      return std::nullopt;
    }

    return *value;
  }

  /** @brief 按指定类型读取全局属性值。 */
  template <typename Property>
  [[nodiscard]] std::optional<std::remove_cv_t<std::remove_reference_t<Property>>> try_get() const {
    using property_type = std::remove_cv_t<std::remove_reference_t<Property>>;
    static_assert(std::is_copy_constructible_v<property_type>,
                  "Reflected property values must be copy constructible");

    const auto ref = get_ref();
    const property_type* value = ref.template try_cast<const property_type>();
    if (value == nullptr) {
      return std::nullopt;
    }

    return *value;
  }

  /** @brief 按指定类型写入实例属性值。 */
  template <typename Property> bool try_set(const any_ref& object, const Property& value) const {
    const auto ref = get_ref(object);
    return ref.try_set(value);
  }

  /** @brief 按指定类型写入全局属性值。 */
  template <typename Property> bool try_set(const Property& value) const {
    return try_set_any(meta::make_any<std::remove_cvref_t<Property>>(value));
  }

private:
  friend class detail::property_access;

  property(const detail::property_record* reflected_property, meta::type owner,
           const detail::base_cast_path* path) noexcept;
  template <bool Mutable>
  basic_value_ref<Mutable> bind_host(typename basic_value_ref<Mutable>::host_ref host) const;
  [[nodiscard]] const detail::property_record* info() const noexcept;

  const detail::property_record* record_ = nullptr;
  meta::type owner_{};
  // 值类型和声明类型共用注册代，未登记的值类型也可借用原生记录。
  const detail::type_record* value_type_ = nullptr;
  const detail::base_cast_path* path_{};
};

} // namespace caors::meta
