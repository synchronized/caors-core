// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_PROPERTY_READER_H_
#define CAORS_META_PROPERTY_READER_H_

#include "caors/base/result.h"
#include "caors/meta/property.h"
#include "caors/meta/registry_ref.h"

namespace caors::meta {

/** @brief 本代本地实例属性的只读绑定。调用者须持有注册表及源对象。 */
class property_reader final {
public:
  /** @brief 获取本地实例属性，拒绝跨代类型和全局属性。 */
  [[nodiscard]] static CAORS_API result<property_reader> bind(const registry_ref& registry,
                                                              const type& owner, string_name name);
  [[nodiscard]] const type& value_type() const noexcept { return value_type_; }
  [[nodiscard]] bool can_borrow() const noexcept { return const_borrow_; }
  /** @brief 借用返回引用的属性；引用随对象失效。 */
  [[nodiscard]] CAORS_API any_ref borrow(const any_ref& object) const;
  /** @brief 求值并拥有按值返回的属性。 */
  [[nodiscard]] CAORS_API any read(const any_ref& object) const;

private:
  bool accepts(const any_ref& object) const noexcept;
  property property_{};
  type owner_{};
  type value_type_{};
  bool const_borrow_ = false;
};

} // namespace caors::meta

#endif
