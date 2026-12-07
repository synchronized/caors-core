// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"

#include "caors/meta/cap/contract.h"
#include <cstdint>

#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>

namespace caors::serialization::cap {
struct codec;
}

namespace caors::serialization {

/** @brief 挂载到原生类型，指定整个计划使用的持久化协议。仅可选择有独立编码策略的协议。 */
template <typename C> struct use_capability;
template <> struct use_capability<cap::codec> {
  static constexpr std::string_view name = "codec";
};
template <> struct use_capability<meta::cap::associative> {
  static constexpr std::string_view name = "associative";
};
template <> struct use_capability<meta::cap::sequence> {
  static constexpr std::string_view name = "sequence";
};
template <> struct use_capability<meta::cap::set> {
  static constexpr std::string_view name = "set";
};
template <> struct use_capability<meta::cap::optional> {
  static constexpr std::string_view name = "optional";
};
template <> struct use_capability<meta::cap::variant> {
  static constexpr std::string_view name = "variant";
};
template <> struct use_capability<meta::cap::enumeration> {
  static constexpr std::string_view name = "enumeration";
};
template <> struct use_capability<meta::cap::scalar> {
  static constexpr std::string_view name = "scalar";
};
template <> struct use_capability<meta::cap::owned_object> {
  static constexpr std::string_view name = "owned_object";
};
template <> struct use_capability<meta::cap::identity_reference> {
  static constexpr std::string_view name = "identity_reference";
};
template <> struct use_capability<meta::cap::representation> {
  static constexpr std::string_view name = "representation";
};

/** @brief 记录默认只采集显式包含的字段，all 表示包含本地实例属性。 */
enum class record_policy { explicit_only, all };
/** @brief inherit 沿用本记录策略；显式字段默认 include。 */
enum class field_policy { inherit, include, exclude };

/** @brief 挂载到属性的稳定数据名与授权策略。空数据名沿用属性名。 */
struct field {
  containers::string name{};
  field_policy policy = field_policy::include;
  bool required = false;
};

namespace detail {
// 标准指针及借用视图须由显式的持久化策略解释。
template <typename T>
inline constexpr bool record_target = std::is_class_v<T> || std::is_union_v<T>;
template <typename T, typename D>
inline constexpr bool record_target<std::unique_ptr<T, D>> = false;
template <typename T> inline constexpr bool record_target<std::shared_ptr<T>> = false;
template <typename T> inline constexpr bool record_target<std::weak_ptr<T>> = false;
template <typename T> inline constexpr bool record_target<std::reference_wrapper<T>> = false;
template <typename T, std::size_t N> inline constexpr bool record_target<std::span<T, N>> = false;
template <typename C, typename Traits>
inline constexpr bool record_target<std::basic_string_view<C, Traits>> = false;
} // namespace detail

/** @brief 挂载到反射类型上的显式记录授权。 */
struct record {
  record_policy policy = record_policy::explicit_only;
  /** @brief 此 GUID 的局部存档版本。0 表示未版本化，导出迁移契约时须指定正版本。 */
  std::uint32_t version = 0;
  /** @brief 注册时按实际目标填写；冻结时据此检查普通 Record 的准入资格。 */
  identity::type_id target{};

  template <typename T>
  friend void bind_metadata_target(std::type_identity<T>, record& value) noexcept {
    using native = std::remove_cvref_t<T>;
    value.target = detail::record_target<native> ? identity::type_id_of<native>() : identity::type_id{};
  }
};

/** @brief Variant 的持久化授权。非 nil 域内的稳定 ID 按原生分支下标排列，允许零值。 */
struct variant_schema {
  identity::guid domain;
  containers::vector<std::uint32_t> alternative_ids;
};

/** @brief 显式构造参数对应的直接字段逻辑名，按原生参数顺序排列。 */
struct constructor_binding {
  containers::vector<containers::string> fields;
  constructor_binding(std::initializer_list<containers::string> names) : fields(names) {}
};

/** @brief 显式工厂的参数字段，以其签名顺序列出。 */
struct factory_binding {
  containers::vector<containers::string> fields;
  factory_binding(std::initializer_list<containers::string> names) : fields(names) {}
};

} // namespace caors::serialization

namespace caors::identity::detail {
template <> inline constexpr bool runtime_provided_type<serialization::cap::codec> = true;
template <> inline constexpr bool runtime_provided_type<serialization::field> = true;
template <> inline constexpr bool runtime_provided_type<serialization::record> = true;
template <> inline constexpr bool runtime_provided_type<serialization::variant_schema> = true;
template <> inline constexpr bool runtime_provided_type<serialization::constructor_binding> = true;
template <> inline constexpr bool runtime_provided_type<serialization::factory_binding> = true;
template <class C>
inline constexpr bool runtime_provided_type<serialization::use_capability<C>> =
    runtime_provided_type<C>;
}
