// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid.h"

#include <functional>
#include <optional>
#include <string_view>

namespace caors {
/** @brief 持久类型身份，仅保存显式声明的 GUID。默认 nil 表示未指定，不持有注册代。 */
class stable_type_id final {
public:
  constexpr stable_type_id() noexcept = default;
  explicit constexpr stable_type_id(caors::guid id) noexcept : id_(id) {}
  /** @brief 无持久身份。 */
  [[nodiscard]] static constexpr stable_type_id nil() noexcept { return {}; }
  /** @brief 使用与 guid 相同的文本格式，格式错误返回空 optional。 */
  [[nodiscard]] static constexpr std::optional<stable_type_id> parse(std::string_view text) noexcept {
    if (auto id = guid::parse(text))
      return stable_type_id{*id};
    return std::nullopt;
  }
  /** @brief 在编译期校验类型身份字面量。 */
  [[nodiscard]] static consteval stable_type_id literal(std::string_view text) {
    return stable_type_id{guid::literal(text)};
  }

  /** @brief 取出存档中的原始 GUID，不生成新身份。 */
  [[nodiscard]] constexpr caors::guid value() const noexcept { return id_; }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return bool(id_); }
  constexpr auto operator<=>(const stable_type_id&) const noexcept = default;

private:
  caors::guid id_{};
};

} // namespace caors

/** @brief 进程内散列。持久化时请保存身份本身。 */
template <> struct std::hash<caors::stable_type_id> {
  std::size_t operator()(caors::stable_type_id id) const noexcept {
    return caors::guid_hash{}(id.value());
  }
};
