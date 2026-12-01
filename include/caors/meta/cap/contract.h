// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_CONTRACT_H_
#define CAORS_META_CAP_CONTRACT_H_

#include "caors/meta/capability_traits.h"

namespace caors::meta::cap {
namespace detail {
template <typename> struct protocol_identity;
}
/** @brief 协议声明仅关联类型，Facade 可在公共能力头中稍后定义。 */
template <typename C>
concept capability_contract = requires {
  typename C::ops_type;
  typename C::facade_type;
};
/** @brief 内置或外部协议以 Contract 类型标识；标识独立于原生类型及函数表类型。 */
template <typename Contract> capability_id contract_id() noexcept {
  return capability_key_of<detail::protocol_identity<Contract>>();
}
/** @brief 无配置的协议使用空数据。 */
struct empty_data {};
} // namespace caors::meta::cap

#endif
