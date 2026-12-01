// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_IDENTITY_REFERENCE_CONTRACT_H_
#define CAORS_META_CAP_IDENTITY_REFERENCE_CONTRACT_H_

#include "caors/base/guid.h"
#include "caors/base/type_id.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

namespace caors::meta::cap {
/** @brief 读写宿主保存的 GUID。nil 表示空引用，读取无须解析目标。 */
struct identity_reference_ops {
  base::guid (*read)(const void*) = nullptr;
  bool (*write)(void*, base::guid) = nullptr;
};
/** @brief 共享引用域的进程内类型 ID 以及声明目标的原生类型。 */
struct identity_reference_data {
  base::type_id domain{};
  meta::type (*target_type)(const meta::type&) noexcept = nullptr;
};
template <typename T> struct identity_reference_traits;
class identity_reference_facade;
template <access> class identity_reference_view;
/** @brief 领域定义的单 GUID 引用。目标的解析与生命周期由领域管理。 */
struct identity_reference {
  template <typename T> using traits_type = identity_reference_traits<T>;
  using ops_type = identity_reference_ops;
  using data_type = identity_reference_data;
  using facade_type = identity_reference_facade;
  template <access A> using view_type = identity_reference_view<A>;
  static bool validate(const capability_binding<identity_reference>& b) noexcept {
    return b.ops.read && b.data.domain && b.data.target_type;
  }
};
} // namespace caors::meta::cap

#endif
