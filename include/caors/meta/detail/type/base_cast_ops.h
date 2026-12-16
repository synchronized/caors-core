// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <concepts>
#include <type_traits>

namespace caors::meta::detail {

/** @brief 沿一条原生继承关系调整地址，保留宿主的只读性。 */
struct base_cast_ops {
  const void* (*const_upcast)(const void*) noexcept = nullptr;
  void* (*mutable_upcast)(void*) noexcept = nullptr;

  [[nodiscard]] constexpr bool valid() const noexcept { return const_upcast && mutable_upcast; }
};

/** @brief 为可公开、无歧义转换的原生基类生成只读和可写的转换入口。 */
template <typename Derived, typename Base>
  requires(std::derived_from<Derived, Base> && !std::same_as<Derived, Base>)
[[nodiscard]] constexpr base_cast_ops base_cast_ops_for() noexcept {
  using derived_type = std::remove_cv_t<Derived>;
  using base_type = std::remove_cv_t<Base>;
  return {
      [](const void* value) noexcept -> const void* {
        return static_cast<const base_type*>(static_cast<const derived_type*>(value));
      },
      [](void* value) noexcept -> void* {
        return static_cast<base_type*>(static_cast<derived_type*>(value));
      },
  };
}

} // namespace caors::meta::detail
