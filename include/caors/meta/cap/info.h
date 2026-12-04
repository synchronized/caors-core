// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/guid.h"
#include "caors/meta/cap/contract.h"

namespace caors::meta::cap {
/** @brief 能力类型的可选稳定描述信息。 */
struct capability_info {
  capability_key key{};
  std::string_view name{};
  guid stable_guid{};
  std::uint32_t version = 0;

  [[nodiscard]] bool valid() const noexcept { return static_cast<bool>(key); }
  [[nodiscard]] bool named() const noexcept { return !name.empty(); }
};

/**
 * @brief 能力类型的描述信息扩展点。
 *
 * `capability_key` 仍是当前进程内的快速查询 key；`name`、`stable_guid` 和 `version` 用于诊断、
 * 插件协议和未来跨模块协商。默认表示该能力没有稳定描述信息。
 */
template <typename Capability> struct capability_traits {
  static constexpr std::string_view name{};
  static constexpr guid stable_guid{};
  static constexpr std::uint32_t version = 0;
};

/** @brief 返回能力类型的查询 key 和可选稳定描述信息。 */
template <typename Capability> [[nodiscard]] capability_info capability_info_of() noexcept {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  return capability_info{
      contract_id<capability_type>(),
      capability_traits<capability_type>::name,
      capability_traits<capability_type>::stable_guid,
      capability_traits<capability_type>::version,
  };
}

} // namespace caors::meta::cap
