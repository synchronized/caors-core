// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_PARENT_CAST_OPS_H_
#define CAORS_META_DETAIL_PARENT_CAST_OPS_H_

#include "caors/base/type_id.h"

namespace caors::meta::detail {

using parent_const_upcast_fn = const void* (*)(const void*) noexcept;
using parent_mutable_upcast_fn = void* (*)(void*) noexcept;

/** @brief 子类型到直接父类型的安全 upcast 函数表。 */
struct parent_cast_ops {
  type_id parent{};
  parent_const_upcast_fn const_upcast = nullptr;
  parent_mutable_upcast_fn mutable_upcast = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return parent && const_upcast != nullptr && mutable_upcast != nullptr;
  }
};

template <typename Child, typename Parent>
[[nodiscard]] constexpr parent_cast_ops parent_cast_ops_for() noexcept {
  using child_type = std::remove_cv_t<std::remove_reference_t<Child>>;
  using parent_type = std::remove_cv_t<std::remove_reference_t<Parent>>;
  static_assert(std::is_base_of_v<parent_type, child_type>, "Parent must be a base class of Child");

  return parent_cast_ops{
      runtime_type_of<parent_type>(),
      [](const void* value) noexcept -> const void* {
        return value != nullptr
                   ? static_cast<const parent_type*>(static_cast<const child_type*>(value))
                   : nullptr;
      },
      [](void* value) noexcept -> void* {
        return value != nullptr ? static_cast<parent_type*>(static_cast<child_type*>(value))
                                : nullptr;
      },
  };
}

} // namespace caors::meta::detail

#endif
