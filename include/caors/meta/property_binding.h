// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_PROPERTY_BINDING_H_
#define CAORS_META_PROPERTY_BINDING_H_

#include "caors/base/result.h"
#include "caors/meta/property.h"
#include "caors/meta/registry_ref.h"

namespace caors::meta {

/** @brief 本代本地实例属性的读写绑定。调用者须持有注册表及源对象。 */
class property_binding final {
public:
  /** @brief 获取本地实例属性，拒绝跨代类型和全局属性。 */
  [[nodiscard]] static CAORS_API result<property_binding> bind(const registry_ref& registry,
                                                               const type& owner, string_name name);
  [[nodiscard]] const type& value_type() const noexcept { return value_type_; }
  [[nodiscard]] bool can_borrow() const noexcept { return const_borrow_; }
  /** @brief 借用返回引用的属性；引用随对象失效。 */
  [[nodiscard]] CAORS_API any_ref borrow(const any_ref& object) const;
  [[nodiscard]] bool can_borrow_mutable() const noexcept { return mutable_borrow_; }
  [[nodiscard]] bool can_set() const noexcept { return setter_; }
  /** @brief 直接借用可写属性，源对象必须可写。 */
  [[nodiscard]] CAORS_API any_ref borrow_mutable(const any_ref& object) const;
  /** @brief 通过登记的 setter 安装同代同类型候选。 */
  [[nodiscard]] CAORS_API bool set(const any_ref& object, const any& value) const;
  /** @brief 求值并拥有按值返回的属性。 */
  [[nodiscard]] CAORS_API any read(const any_ref& object,
                                   memory_resource* resource = nullptr) const;

private:
  bool accepts(const any_ref& object) const noexcept;
  property property_{};
  type owner_{};
  type value_type_{};
  bool const_borrow_ = false;
  bool mutable_borrow_ = false;
  bool setter_ = false;
};

} // namespace caors::meta

#endif
