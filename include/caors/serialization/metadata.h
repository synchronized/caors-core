// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/string.h"
#include "caors/base/vector.h"
#include "caors/base/guid.h"

#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace caors::meta::cap {
struct associative;
struct sequence;
struct set;
struct optional;
struct variant;
struct enumeration;
struct scalar;
struct owned_object;
struct identity_reference;
struct representation;
}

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
  base::string name{};
  field_policy policy = field_policy::include;
  bool required = false;
};

/** @brief 挂载到反射类型上的显式记录授权。 */
struct record {
  record_policy policy = record_policy::explicit_only;
  /** @brief 此 GUID 的局部存档版本。0 表示未版本化，导出迁移契约时须指定正版本。 */
  std::uint32_t version = 0;
};

/** @brief Variant 的持久化授权。非 nil 域内的稳定 ID 按原生分支下标排列，允许零值。 */
struct variant_schema {
  base::guid domain;
  base::vector<std::uint32_t> alternative_ids;
};

/** @brief 显式构造参数对应的直接字段逻辑名，按原生参数顺序排列。 */
struct constructor_binding {
  base::vector<base::string> fields;
  constructor_binding(std::initializer_list<base::string> names) : fields(names) {}
};

/** @brief 显式工厂的参数字段，以其签名顺序列出。 */
struct factory_binding {
  base::vector<base::string> fields;
  factory_binding(std::initializer_list<base::string> names) : fields(names) {}
};

} // namespace caors::serialization
