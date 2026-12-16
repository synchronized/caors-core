// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/identity/guid.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_id.h"
#include "caors/memory/memory_resource.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/native_type_ops.h"
#include "caors/identity/stable_type_id.h"
#include "caors/meta/value/any_ref_fwd.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

namespace caors::meta {

class any;
class argument;
class invoke_result;
class registry;
class type;
class property;
class method;
class overloads;
class module;
class construction;
class construction_range;
struct nested_type;

template <typename T> [[nodiscard]] type resolve();

namespace detail {

struct type_record;
struct type_descriptor;
class type_access;
struct construction_record;
struct base_record;
struct property_record;
class overloads_record;
struct nested_type_record;
template <typename Member, typename Record> class member_range;

} // namespace detail

/** @brief 按登记顺序借用直接基类。 */
using base_range = detail::member_range<type, detail::base_record>;

/** @brief 按声明顺序遍历属性的借用视图。 */
using property_range = detail::member_range<property, detail::property_record>;
/** @brief 按声明顺序遍历同名方法重载组的借用视图。 */
using method_range = detail::member_range<overloads, detail::overloads_record>;

/** @brief 按声明顺序遍历本地嵌套类型关系的借用视图。 */
using nested_type_range = detail::member_range<nested_type, detail::nested_type_record>;

class declared_members;

/**
 * @brief 元类型只读视图。
 *
 * `meta::type` 不拥有类型数据。它可以表示未注册 C++ 类型，也可以在类型已注册时引用
 * `meta::registry` 中 append-only 保存的注册数据。视图复制成本低，适合作为对外查询结果。
 */
class CAORS_API type {
public:
  constexpr type() noexcept = default;

  [[nodiscard]] bool valid() const noexcept;
  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] type_id id() const noexcept;
  /** @brief 两个有效视图是否属于同一注册表且指向相同原生类型。 */
  [[nodiscard]] bool same_context_type(const type& other) const noexcept {
    return valid() && other.valid() && registry_ == other.registry_ && id() == other.id();
  }
  /** @brief 取得登记名或原生名称。首次驻留原生名称遇到额度限制时返回空，可稍后重试。 */
  [[nodiscard]] string_name name() const noexcept;
  /** @brief 当前登记或原生声明的持久身份，无声明返回空身份。 */
  [[nodiscard]] stable_type_id stable_id() const noexcept;
  /** @brief 按登记顺序借用所有直接基类；没有登记基类时范围为空。 */
  [[nodiscard]] base_range bases() const noexcept;
  /** @brief 查询本代绑定的标量分类；缺少绑定时返回 none。 */
  [[nodiscard]] cap::scalar_kind scalar() const noexcept;
  [[nodiscard]] bool is_scalar() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] std::size_t alignment() const noexcept;
  /** @brief 查询类型是否支持默认值构造能力。 */
  [[nodiscard]] bool value_constructible() const noexcept;
  /** @brief 查询当前注册目标拥有的元数据。无效视图返回空集合，结果借用所属注册代。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  /** @brief 按登记顺序借用本类型的构造和工厂签名，须保持所属注册代有效。 */
  [[nodiscard]] construction_range constructions() const noexcept;

  /** @brief 只查询本类型直接登记的成员，视图借用同一注册代。 */
  [[nodiscard]] declared_members declared() const noexcept;
  /** @brief 按基类在前、同一类型按登记顺序借用可见属性，须保持注册代有效。 */
  [[nodiscard]] property_range properties() const noexcept;
  [[nodiscard]] property find_property(string_name name) const;
  [[nodiscard]] property find_property(std::string_view name) const;
  /** @brief 按基类在前、同一类型按登记顺序借用可见方法重载组，须保持注册代有效。 */
  [[nodiscard]] method_range methods() const noexcept;
  /** @brief 返回按登记顺序的首个同名方法。未命中返回空视图，不检查唯一性或匹配参数。 */
  [[nodiscard]] method find_method(string_name name) const;
  [[nodiscard]] method find_method(std::string_view name) const;
  /** @brief 返回可见的同名重载组。未命中返回空视图，要求唯一时使用 single()。 */
  [[nodiscard]] overloads find_overloads(string_name name) const;
  [[nodiscard]] overloads find_overloads(std::string_view name) const;
  /** @brief 按名同步调用可见成员方法。直接传入位置实参，精确匹配；使用时包含 method.h。 */
  template <cap::access A, typename... Args>
  [[nodiscard]] invoke_result invoke(std::string_view name, basic_any_ref<A> host,
                                     Args&&... args) const;
  /** @brief 借用本类型声明的嵌套类型范围。遍历期间须保持所属注册代有效。 */
  [[nodiscard]] nested_type_range nested_types() const noexcept;
  /** @brief 按 owner 内部短名查询 nested 类型；未命中时返回空视图。 */
  [[nodiscard]] type find_nested(string_name name) const;
  /** @brief 按 owner 内部短名查询 nested 类型；未命中时返回空视图。 */
  [[nodiscard]] type find_nested(std::string_view name) const;

  /** @brief 按协议选择本类型的完整绑定。能力缺失时返回空 Facade。 */
  template <cap::contract C> [[nodiscard]] typename C::facade_type capability() const noexcept {
    return typename C::facade_type{*this, cap::detail::selected_binding<C>(*this)};
  }

  /** @brief 借用静态存储表。仅可借用的原生类型返回空指针。 */
  [[nodiscard]] const caors::storage_ops* storage_ops() const noexcept;
  /** @brief 借用静态构造与赋值操作。无原生描述时返回空指针。 */
  [[nodiscard]] const native_type_ops* native_ops() const noexcept;

private:
  friend class detail::type_access;
  friend class declared_members;

  type(const registry* registry, const detail::type_record* record) noexcept
      : registry_(registry), record_(record) {}

  const registry* registry_ = nullptr;
  const detail::type_record* record_ = nullptr;
};

/** @brief 本类型直接登记的成员视图。按值保存类型句柄，须保持注册代有效。 */
class CAORS_API declared_members {
public:
  /** @brief 按登记顺序借用本类型声明的属性，须保持注册代有效。 */
  [[nodiscard]] property_range properties() const noexcept;
  [[nodiscard]] property find_property(string_name name) const;
  [[nodiscard]] property find_property(std::string_view name) const;
  /** @brief 按登记顺序借用本类型声明的方法重载组，须保持注册代有效。 */
  [[nodiscard]] method_range methods() const noexcept;
  /** @brief 返回按登记顺序的首个同名方法。未命中返回空视图，不检查唯一性或匹配参数。 */
  [[nodiscard]] method find_method(string_name name) const;
  [[nodiscard]] method find_method(std::string_view name) const;
  /** @brief 返回完整的同名重载组。未命中返回空视图，要求唯一时使用 single()。 */
  [[nodiscard]] overloads find_overloads(string_name name) const;
  [[nodiscard]] overloads find_overloads(std::string_view name) const;
  /** @brief 按名同步调用本地成员方法。直接传入位置实参，精确匹配；使用时包含 method.h。 */
  template <cap::access A, typename... Args>
  [[nodiscard]] invoke_result invoke(std::string_view name, basic_any_ref<A> host,
                                     Args&&... args) const;

private:
  friend class type;
  explicit declared_members(type owner) noexcept : owner_(owner) {}
  type owner_;
};

/** @brief 一条本地嵌套声明，包含声明内的短名和同一注册代中的目标类型。 */
struct nested_type {
  string_name name{};
  meta::type type{};
};

} // namespace caors::meta

#include "caors/meta/detail/member_range.h"
