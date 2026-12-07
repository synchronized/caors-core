// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/type_id.h"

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
