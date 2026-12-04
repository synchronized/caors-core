// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/property.h"

namespace caors::meta {

namespace detail {
struct parent_cast_ops;
}

/** @brief 类型级权限；具体位置还受宿主只读性约束。 */
struct property_permissions {
  bool readable{};
  bool const_borrow{};
  bool mutable_borrow{};
  bool copy_write{};
  bool move_write{};
  bool has_setter{};
};

/** @brief 预解析的实例属性绑定。所属注册代须活过绑定和由它取得的位置。 */
class property_binding final {
public:
  /** @brief 校验宿主类型并缓存继承路径，失败返回登记错误。 */
  [[nodiscard]] static CAORS_API result<property_binding> compile(const type& host,
                                                                  const property& member);
  [[nodiscard]] CAORS_API value_ref bind(any_ref host) const;
  [[nodiscard]] CAORS_API const_value_ref bind(const_any_ref host) const;
  const type& value_type() const noexcept { return value_type_; }
  const property_permissions& access() const noexcept { return permissions_; }

private:
  template <bool Mutable>
  basic_value_ref<Mutable> bind_host(typename basic_value_ref<Mutable>::host_ref host) const;
  const detail::property_record* record_{};
  type owner_{};
  type declaring_{};
  type value_type_{};
  std::span<const detail::parent_cast_ops> base_path_{};
  property_permissions permissions_{};
};
} // namespace caors::meta
