// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_OBJECT_REGISTRATION_H_
#define CAORS_OBJECT_REGISTRATION_H_

#include "caors/object/factory.h"
#include "caors/object/registry.h"
#include "caors/registration/batch.h"

namespace caors::registration::detail {

struct object_type_initializer {
  template <typename T> static void attach(type_builder<T>& builder) noexcept {
    builder.prepare_ = prepare<typename type_builder<T>::value_type>;
  }

private:
  template <typename T>
  static error prepare(meta::registry& registry, meta::detail::pending_type_record& pending) {
    static_assert(std::is_base_of_v<meta::object, T>);
    if constexpr (!std::is_same_v<T, meta::object>) {
      if (const error status = objects::detail::ensure_object_base_registered(registry); status)
        return status;
      using base_type = typename meta::detail::object_base_type_traits<T>::type;
      if (!pending.parent_id() && registry.find_type<base_type>()) {
        pending.set_parent_id(meta::detail::static_type_id<base_type>());
        pending.set_parent_cast(parent_cast_ops_for<T, base_type>());
      }
    }
    const auto key = meta::capability_key_of<objects::detail::object_factory_ops>();
    return pending.contains_capability(key)
               ? error{}
               : pending.add_capability(key, objects::detail::object_factory_ops_ptr_of<T>());
  }
};

} // namespace caors::registration::detail

namespace caors::objects {

/** @brief 在显式上下文中准备旧 Object 类型，校验或提交时补齐对象基类与工厂。 */
template <typename T>
[[nodiscard]] registration::type_builder<T>
object_type(meta::context& ctx, std::string_view name = traits::type_identity<T>::name()) {
  auto builder = registration::type_<T>(ctx, name);
  registration::detail::object_type_initializer::attach(builder);
  return builder;
}

/** @brief 在默认上下文中准备使用旧 Object 工厂的类型。 */
template <typename T>
[[nodiscard]] registration::type_builder<T>
object_type(std::string_view name = traits::type_identity<T>::name()) {
  return object_type<T>(meta::default_context(), name);
}

/** @brief 将旧 Object 注册项加入批次，沿用批次的上下文和提交顺序。 */
template <typename T>
registration::type_builder<T>&
object_type(registration::batch_builder& batch,
            std::string_view name = traits::type_identity<T>::name()) {
  auto& builder = batch.type_<T>(name);
  registration::detail::object_type_initializer::attach(builder);
  return builder;
}

} // namespace caors::objects

#endif
