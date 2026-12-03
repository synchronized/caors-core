// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_PROPERTY_BINDING_H_
#define CAORS_META_PROPERTY_BINDING_H_

#include "caors/base/containers.h"
#include "caors/base/result.h"
#include "caors/meta/detail/parent_cast_ops.h"
#include "caors/meta/property.h"
#include "caors/meta/registry_ref.h"

namespace caors::meta {

template <bool Mutable> class basic_value_ref;

/** @brief 同一注册代中宿主与实例属性的读写绑定。调用者须持有注册表及源对象。 */
class property_binding final {
public:
  /** @brief 获取本地实例属性，拒绝跨代类型和全局属性。 */
  [[nodiscard]] static CAORS_API result<property_binding> bind(const registry_ref& registry,
                                                               const type& owner, string_name name);
  /** @brief 绑定已解析的本代实例属性，供遍历属性编译计划时使用。 */
  [[nodiscard]] static CAORS_API result<property_binding> bind(const registry_ref& registry,
                                                               const property& member);
  /** @brief 将已解析属性绑定到具体宿主，并保存宿主到属性声明类的转换路径。 */
  [[nodiscard]] static CAORS_API result<property_binding>
  bind(const registry_ref& registry, const type& host, const property& member);
  /** @brief 将同代宿主绑定为属性位置，保留宿主的读写权限。 */
  [[nodiscard]] CAORS_API basic_value_ref<true> bind(any_ref host) const;
  [[nodiscard]] CAORS_API basic_value_ref<false> bind(const_any_ref host) const;
  [[nodiscard]] const type& value_type() const noexcept { return value_type_; }
  /** @brief 属性支持通过成员或 getter 取值。引用值能否复制取决于值类型。 */
  [[nodiscard]] bool can_get() const noexcept { return has_getter_; }
  [[nodiscard]] bool can_borrow() const noexcept { return const_borrow_; }
  /** @brief 借用返回引用的属性；引用随对象失效。 */
  [[nodiscard]] CAORS_API const_any_ref borrow(const_any_ref object) const;
  [[nodiscard]] bool can_borrow_mutable() const noexcept { return mutable_borrow_; }
  [[nodiscard]] bool can_set() const noexcept { return copy_setter_ || move_setter_; }
  [[nodiscard]] bool can_set_copy() const noexcept { return copy_setter_; }
  [[nodiscard]] bool can_set_move() const noexcept { return move_setter_; }
  /** @brief 检查宿主类型及注册代，不执行 getter。 */
  [[nodiscard]] CAORS_API bool accepts(const_any_ref object) const noexcept;
  /** @brief 通过 setter 复制或移动借用的源对象。移动失败后源对象可能已改变。 */
  [[nodiscard]] CAORS_API bool set_copy(const any_ref& object, const_any_ref source) const;
  [[nodiscard]] CAORS_API bool set_move(const any_ref& object, any& source) const;
  /** @brief 直接借用可写属性，源对象必须可写。 */
  [[nodiscard]] CAORS_API any_ref borrow_mutable(const any_ref& object) const;
  /** @brief 通过登记的 setter 安装同代同类型候选。 */
  [[nodiscard]] CAORS_API bool set(const any_ref& object, const any& value) const;
  /** @brief 求值并拥有按值返回的属性。 */
  [[nodiscard]] CAORS_API any read(const_any_ref object, memory_resource* resource = nullptr) const;

private:
  [[nodiscard]] const void* declaring_address(const void* host) const noexcept;
  [[nodiscard]] void* declaring_address(void* host) const noexcept;

  base::vector<detail::parent_cast_ops> base_path_;
  property property_{};
  type owner_{};
  type value_type_{};
  bool const_borrow_ = false;
  bool mutable_borrow_ = false;
  bool has_getter_ = false;
  bool copy_setter_ = false;
  bool move_setter_ = false;
};

} // namespace caors::meta

#endif
