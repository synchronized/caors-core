// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/guid.h"
#include "caors/base/memory_resource.h"
#include "caors/base/string_name.h"
#include "caors/base/type_id.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/cap/wrapper/traits.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/native_type_ops.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>

namespace caors::meta {

class any;
class argument;
class context;
class registry;
class type;
class property;
class method;
class method_set;
class module;
class native_construction;
struct nested_type;
enum class construction_source;

[[nodiscard]] CAORS_API registry& get_registry() noexcept;
[[nodiscard]] CAORS_API context& default_context() noexcept;
template <typename T> [[nodiscard]] type resolve();
template <typename T> [[nodiscard]] type find();

namespace detail {

class type_record;
struct native_type_descriptor;
class type_access;
class property_record;
class method_set_record;
struct nested_type_data;
template <typename Member, typename Record> class member_range;

} // namespace detail

/** @brief 按声明顺序遍历属性的借用视图。 */
using property_range = detail::member_range<property, detail::property_record>;
/** @brief 按声明顺序遍历同名方法重载组的借用视图。 */
using method_range = detail::member_range<method_set, detail::method_set_record>;

/** @brief 按声明顺序遍历本地嵌套类型关系的借用视图。 */
using nested_type_range = detail::member_range<nested_type, detail::nested_type_data>;

/** @brief 类型成员查询范围。 */
enum class member_search {
  local_only,
  include_bases,
};

using wrapper_semantics = caors::meta::cap::wrapper_semantics;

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
  [[nodiscard]] string_name name() const noexcept;
  [[nodiscard]] caors::guid guid() const noexcept;
  [[nodiscard]] type_id parent_id() const noexcept;
  [[nodiscard]] type parent() const noexcept;
  /** @brief 查询本代绑定的标量分类；缺少绑定时返回 none。 */
  [[nodiscard]] cap::scalar_kind scalar() const noexcept;
  [[nodiscard]] bool is_scalar() const noexcept;
  [[nodiscard]] wrapper_semantics wrapper() const noexcept;
  /** @brief 按本代解析指针或包装类型的目标。没有可描述的目标时返回空视图。 */
  [[nodiscard]] type wrapped_type() const noexcept;
  [[nodiscard]] bool indirect() const noexcept;
  [[nodiscard]] bool nullable() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] std::size_t alignment() const noexcept;
  /**
   * @brief 查询该类型是否能通过高层创建入口构造运行期值。
   *
   * 调用创建 API 时应包含 `caors/meta/type_creation.h` 或 `caors/meta.h`，以获得
   * `meta::any` 的完整定义。
   */
  [[nodiscard]] bool constructible() const noexcept;
  /** @brief 查询该类型是否能使用指定参数数量通过高层创建入口构造运行期值。 */
  [[nodiscard]] bool constructible(std::size_t argument_count) const noexcept;
  /** @brief 查询类型是否支持默认值构造能力。 */
  [[nodiscard]] bool value_constructible() const noexcept;
  /** @brief 创建运行期值，优先 factory，再匹配无参 constructor，最后回退默认值构造能力。 */
  [[nodiscard]] any create(memory::memory_resource* result_resource = nullptr) const;
  /** @brief 使用运行期参数列表创建运行期值；非空参数列表按精确参数匹配构造签名。 */
  [[nodiscard]] any create(std::span<const argument> arguments,
                           memory::memory_resource* result_resource = nullptr) const;
  /** @brief 从指定来源选择唯一匹配的原生签名。失败返回空句柄，成功后可转移所有权及销毁回调。 */
  [[nodiscard]] any create(construction_source source, std::span<const argument> arguments = {},
                           memory::memory_resource* result_resource = nullptr) const;
  /** @brief 使用类型默认值构造能力创建运行期值，只使用原生默认构造。 */
  [[nodiscard]] any create_value(memory::memory_resource* result_resource = nullptr) const;
  /** @brief 查询当前注册目标拥有的元数据。无效视图返回空集合，结果借用所属注册代。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  /** @brief 按登记顺序借用本类型的构造和工厂签名，须保持所属注册代有效。 */
  [[nodiscard]] std::span<const native_construction> constructions() const noexcept;
  /** @brief 按登记顺序借用本类型声明的属性，须保持注册代有效。 */
  [[nodiscard]] property_range properties() const noexcept;
  [[nodiscard]] property find_property(string_name name,
                                       member_search search = member_search::local_only) const;
  [[nodiscard]] property find_property(std::string_view name,
                                       member_search search = member_search::local_only) const;
  /** @brief 按登记顺序借用本类型声明的方法重载组，须保持注册代有效。 */
  [[nodiscard]] method_range methods() const noexcept;
  [[nodiscard]] method_set find_method(string_name name,
                                       member_search search = member_search::local_only) const;
  [[nodiscard]] method_set find_method(std::string_view name,
                                       member_search search = member_search::local_only) const;
  /** @brief 借用本类型声明的嵌套类型范围。遍历需包含 member_range.h，并保持所属注册代有效。 */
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
  [[nodiscard]] const core::storage_ops* storage_ops() const noexcept;
  /** @brief 借用静态构造与赋值操作。无原生描述时返回空指针。 */
  [[nodiscard]] const native_type_ops* native_ops() const noexcept;

private:
  friend class detail::type_access;

  type(const registry* registry, const detail::native_type_descriptor* native,
       const detail::type_record* data) noexcept
      : registry_(registry), native_(native), data_(data) {}

  const registry* registry_ = nullptr;
  const detail::native_type_descriptor* native_ = nullptr;
  const detail::type_record* data_ = nullptr;
};

/** @brief 一条本地嵌套声明，包含声明内的短名和同一注册代中的目标类型。 */
struct nested_type {
  string_name name{};
  meta::type type{};
};

} // namespace caors::meta
