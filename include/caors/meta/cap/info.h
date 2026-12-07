// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"
#include "caors/meta/cap/contract.h"

namespace caors::meta::cap {
/** @brief 能力类型的可选稳定描述信息。 */
struct contract_info {
  type_id key{};
  std::string_view name{};
  guid stable_guid{};
  std::uint32_t version = 0;

  [[nodiscard]] bool valid() const noexcept { return static_cast<bool>(key); }
  [[nodiscard]] bool named() const noexcept { return !name.empty(); }
};

/**
 * @brief 能力类型的描述信息扩展点。
 *
 * `key` 是协议类型在当前运行时的编号。`name`、`stable_guid` 和 `version` 用于诊断、
 * 插件协议和未来跨模块协商。默认表示该能力没有稳定描述信息。
 */
template <typename Capability> struct contract_traits {
  static constexpr std::string_view name{};
  static constexpr guid stable_guid{};
  static constexpr std::uint32_t version = 0;
};

/** @brief 返回能力类型的查询 key 和可选稳定描述信息。 */
template <typename Capability> [[nodiscard]] contract_info contract_info_of() noexcept {
  using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
  return contract_info{
      contract_id<capability_type>(),
      contract_traits<capability_type>::name,
      contract_traits<capability_type>::stable_guid,
      contract_traits<capability_type>::version,
  };
}

} // namespace caors::meta::cap
