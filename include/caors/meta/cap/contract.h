// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"

namespace caors::meta::cap {
struct argument_conversion;
struct associative;
struct enumeration;
struct identity_reference;
struct optional;
struct owned_object;
struct representation;
struct scalar;
struct sequence;
struct sequence_identity;
struct set;
struct tuple;
struct variant;
namespace detail {
struct owned_candidate_declarations;
}
}

namespace caors::identity::detail {
// 这些具体协议由 Runtime 提供；插件自定义协议通过宿主键接入。
template <> inline constexpr bool runtime_provided_type<meta::cap::argument_conversion> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::associative> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::enumeration> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::identity_reference> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::optional> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::owned_object> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::representation> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::scalar> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::sequence> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::sequence_identity> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::set> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::tuple> = true;
template <> inline constexpr bool runtime_provided_type<meta::cap::variant> = true;
template <>
inline constexpr bool runtime_provided_type<meta::cap::detail::owned_candidate_declarations> = true;
}

namespace caors::meta::cap {
/** @brief 协议声明仅关联类型，Facade 可在公共能力头中稍后定义。 */
template <typename C>
concept contract = requires {
  typename C::ops_type;
  typename C::facade_type;
};
/** @brief 以 Contract 自身的原生类型编号查询本进程内的协议绑定。 */
template <typename Contract> [[nodiscard]] type_id contract_id() noexcept {
  return type_id_of<Contract>();
}
/** @brief 无配置的协议使用空数据。 */
struct empty_data {};
} // namespace caors::meta::cap
