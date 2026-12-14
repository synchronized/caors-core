// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_guid.h"

#include <functional>

namespace caors::meta {
/** @brief 持久类型身份，仅保存显式声明的 GUID。默认 nil 表示未指定，不持有注册代。 */
class stable_type_id final {
public:
  constexpr stable_type_id() noexcept = default;
  explicit constexpr stable_type_id(caors::guid id) noexcept : id_(id) {}
  /** @brief 取出存档中的原始 GUID，不生成新身份。 */
  [[nodiscard]] constexpr caors::guid value() const noexcept { return id_; }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return bool(id_); }
  constexpr auto operator<=>(const stable_type_id&) const noexcept = default;

private:
  caors::guid id_{};
};

/** @brief 按 type_guid_traits 读取声明身份，未声明则返回空身份。 */
template <typename T> [[nodiscard]] constexpr stable_type_id declared_stable_type_id() noexcept {
  return stable_type_id{caors::declared_type_guid<T>()};
}
} // namespace caors::meta

/** @brief 进程内散列。持久化时请保存身份本身。 */
template <> struct std::hash<caors::meta::stable_type_id> {
  std::size_t operator()(caors::meta::stable_type_id id) const noexcept {
    return caors::guid_hash{}(id.value());
  }
};
