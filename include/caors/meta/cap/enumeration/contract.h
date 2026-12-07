// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/string_name.h"
#include "caors/containers/vector.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/metadata_set.h"

#include <cstdint>
#include <string_view>
#include <variant>

namespace caors::meta::cap {
/** @brief 保留原生底层符号的枚举数值，包括尚未命名的值。 */
using enumeration_number = std::variant<std::int64_t, std::uint64_t>;
/** @brief 枚举名称及其数值；同值的第一个名称是规范名称。 */
struct enumeration_entry {
  enumeration_entry() = default;
  enumeration_entry(identity::string_name name, enumeration_number value) : name(name), value(value) {}
  identity::string_name name;
  enumeration_number value;
  /** @brief 仅此登记项的注解，同值别名分别保存。 */
  [[nodiscard]] const metadata_set& metadata() const noexcept { return metadata_; }
  /** @brief 构建绑定期间编辑本项的注解。 */
  [[nodiscard]] metadata_set& metadata() noexcept { return metadata_; }

private:
  metadata_set metadata_;
};
/** @brief 冻结后按声明顺序保存名称和别名。 */
struct enumeration_data {
  containers::vector<enumeration_entry> entries;
  /** @brief 在宿主注册代中查询整数底层类型。 */
  meta::type (*underlying_type)(const meta::type&) noexcept = nullptr;
  bool is_signed = false;
  [[nodiscard]] const enumeration_entry* find(std::string_view name) const noexcept {
    for (const auto& e : entries)
      if (e.name.view() == name)
        return &e;
    return nullptr;
  }
  [[nodiscard]] const enumeration_entry* find(enumeration_number value) const noexcept {
    for (const auto& e : entries)
      if (e.value == value)
        return &e;
    return nullptr;
  }
};
/** @brief 已擦除的枚举操作；写入同时核对底层范围和本绑定的声明值。 */
struct enumeration_ops {
  enumeration_number (*read)(const void*) noexcept = nullptr;
  bool (*in_range)(enumeration_number) noexcept = nullptr;
  bool (*write)(void*, enumeration_number, const enumeration_data&) noexcept = nullptr;
};
template <typename T> struct enumeration_traits;
class enumeration_facade;
template <access> class enumeration_view;
/** @brief 具有名称、别名和有符号或无符号数值的枚举协议。 */
struct enumeration {
  template <typename T> using traits_type = enumeration_traits<T>;
  using ops_type = enumeration_ops;
  using data_type = enumeration_data;
  using facade_type = enumeration_facade;
  template <access A> using view_type = enumeration_view<A>;
  static bool validate(const binding<enumeration>& b) noexcept {
    if (!b.ops.read || !b.ops.in_range || !b.data.underlying_type)
      return false;
    for (const auto& e : b.data.entries)
      if (!e.name || std::holds_alternative<std::int64_t>(e.value) != b.data.is_signed ||
          !b.ops.in_range(e.value) || b.data.find(e.name.view()) != &e)
        return false;
    return true;
  }
};
} // namespace caors::meta::cap
