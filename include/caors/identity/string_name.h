// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/base/export.h"
#include "caors/base/result.h"
#include "caors/containers/string.h"
#include "caors/memory/default_resource.h"

#include <compare>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace caors::identity {

/** @brief 同一 Runtime 内所有宿主和插件共用的非空名称额度，文本按原始字节计费。 */
struct name_limits {
  std::size_t max_entries = 1U << 20;
  std::size_t max_text_bytes = 64U << 20;
};

/** @brief 在同一把锁下取得的额度和当前用量。 */
struct name_table_stats {
  name_limits limits;
  std::size_t entries = 0;
  std::size_t text_bytes = 0;
};

/**
 * @brief 运行期字符串名。
 *
 * `string_name` 会把文本加入进程内字符串表，相同文本共享同一个稳定 entry 指针。该指针只用于
 * 本次进程运行期的快速比较和查找，不承诺跨进程或跨版本稳定。
 */
class CAORS_API string_name {
public:
  /** @brief 使用缓存的内容哈希，允许容器以借用文本直接查询。 */
  struct hash;

  constexpr string_name() noexcept = default;
  explicit string_name(const char* name);
  explicit string_name(std::string_view name);
  explicit string_name(const std::string& name);

  [[nodiscard]] static constexpr string_name invalid() noexcept { return string_name{}; }
  /** @brief 驻留文本并返回进程寿命的名称。并发安全，空文本无需分配，额度不足抛出
   * system_error，分配失败抛出 bad_alloc，禁用异常时终止。 */
  [[nodiscard]] static string_name intern(std::string_view name);
  /** @brief 驻留新名称；额度用尽返回 no_buffer_space，已存在的名称和空文本始终可取。 */
  [[nodiscard]] static result<string_name, std::error_code> try_intern(std::string_view name);
  /** @brief 仅在 status 成功时驻留；失败写入首个错误并返回空名称。
   * 已有错误时直接返回空名称。空文本成功时也返回空名称，以 status 区分。 */
  [[nodiscard]] static string_name try_intern(std::string_view name, error& status);
  /** @brief 并发安全地查询共享名称表的当前用量和上限。 */
  [[nodiscard]] static name_table_stats statistics();
  /** @brief 调整共享上限；低于现有用量时返回 invalid_argument 并保留原上限。 */
  [[nodiscard]] static std::error_code set_limits(name_limits limits);
  /** @brief 只读查询，无需分配；未命中返回 nullopt，空文本返回已存在的空名称。 */
  [[nodiscard]] static std::optional<string_name> find(std::string_view name);

  [[nodiscard]] constexpr bool empty() const noexcept { return entry_ == nullptr; }
  [[nodiscard]] constexpr explicit operator bool() const noexcept { return entry_ != nullptr; }
  /** @brief 借用不可变字节，视图在共享 Runtime 存活期间有效。 */
  [[nodiscard]] std::string_view view() const noexcept;
  /** @brief 将文本复制到给定 PMR；资源须活过返回字符串。 */
  [[nodiscard]] containers::string
  string(caors::memory::memory_resource& resource = memory::default_resource()) const;
  [[nodiscard]] std::string to_string() const;

  friend constexpr bool operator==(string_name lhs, string_name rhs) noexcept {
    return lhs.entry_ == rhs.entry_;
  }

  friend constexpr bool operator!=(string_name lhs, string_name rhs) noexcept {
    return !(lhs == rhs);
  }

  /** @brief 按文本字节的字典序比较，支持嵌入零字节。 */
  friend std::strong_ordering operator<=>(string_name lhs, string_name rhs) noexcept {
    return lhs.view() <=> rhs.view();
  }
  /** @brief 按字节比较借用文本，无需驻留。 */
  friend std::strong_ordering operator<=>(string_name lhs, std::string_view rhs) noexcept {
    return lhs.view() <=> rhs;
  }

private:
  struct entry;
  class table;

  explicit constexpr string_name(const entry* stored) noexcept : entry_(stored) {}

  const entry* entry_ = nullptr;
};

/** @brief 按文本内容计算运行期哈希，可配合 std::equal_to<> 直接用文本查询。 */
struct string_name::hash {
  using is_transparent = void;

  /** @brief 返回驻留名称缓存的内容哈希；空名称与空文本具有相同哈希。 */
  [[nodiscard]] CAORS_API std::size_t operator()(string_name name) const noexcept;
  /** @brief 计算借用文本的内容哈希，查询时不会驻留文本。 */
  [[nodiscard]] std::size_t operator()(std::string_view text) const noexcept {
    return std::hash<std::string_view>{}(text);
  }
};

[[nodiscard]] CAORS_API bool operator==(string_name lhs, std::string_view rhs) noexcept;
[[nodiscard]] CAORS_API bool operator==(std::string_view lhs, string_name rhs) noexcept;
[[nodiscard]] CAORS_API bool operator!=(string_name lhs, std::string_view rhs) noexcept;
[[nodiscard]] CAORS_API bool operator!=(std::string_view lhs, string_name rhs) noexcept;

} // namespace caors::identity

namespace caors {

using identity::operator!=;
using identity::operator==;
using identity::string_name;

} // namespace caors

namespace std {

template <> struct hash<caors::identity::string_name> {
  [[nodiscard]] std::size_t operator()(caors::identity::string_name name) const noexcept {
    return caors::identity::string_name::hash{}(name);
  }
};

} // namespace std
