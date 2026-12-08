// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/compiler_type_name.h"
#include "caors/base/export.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace caors::identity {

class guid;
class string_name;

/** @brief 当前 Runtime 内递增的类型编号。零无效，编号仅在本进程可用。 */
class type_id {
public:
  constexpr type_id() noexcept = default;
  explicit constexpr type_id(std::uint64_t value) noexcept : value_(value) {}

  [[nodiscard]] static constexpr type_id invalid() noexcept { return type_id{}; }
  [[nodiscard]] constexpr std::uint64_t value() const noexcept { return value_; }
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return value_ != 0; }

  friend constexpr bool operator==(type_id lhs, type_id rhs) noexcept {
    return lhs.value_ == rhs.value_;
  }

  friend constexpr bool operator!=(type_id lhs, type_id rhs) noexcept { return !(lhs == rhs); }

private:
  std::uint64_t value_ = 0;
};

/** @brief 当前映像内绑定共同类型的结果。冲突时保留原编号。 */
enum class type_binding { added, duplicate, conflict, missing };

namespace detail {
// 槽位随映像映射和卸载，无需登记析构，也不把插件地址留在 Runtime。
struct native_type_slot {
  std::atomic<std::uint64_t> id{};
  bool shared{}; // 仅在 Runtime 的登记锁内访问。
};
template <class T> CAORS_LOCAL inline constinit native_type_slot local_slot{};

[[nodiscard]] CAORS_API type_id acquire_type(native_type_slot& slot, bool shared) noexcept;
[[nodiscard]] CAORS_API type_binding bind_type(native_type_slot& slot, type_id id) noexcept;
[[nodiscard]] CAORS_API type_id intern_runtime_type(const char* name, std::size_t length) noexcept;

// 只有底座提供并由各模块共同消费的固定协议使用 Runtime 的具名入口。
template <class T>
inline constexpr bool runtime_provided_type =
    std::is_same_v<T, guid> || std::is_same_v<T, string_name> || std::is_same_v<T, bool> ||
    std::is_same_v<T, int> || std::is_same_v<T, unsigned int> || std::is_same_v<T, float> ||
    std::is_same_v<T, double> || std::is_same_v<T, std::int8_t> ||
    std::is_same_v<T, std::uint8_t> || std::is_same_v<T, std::int16_t> ||
    std::is_same_v<T, std::uint16_t> || std::is_same_v<T, std::int32_t> ||
    std::is_same_v<T, std::uint32_t> || std::is_same_v<T, std::int64_t> ||
    std::is_same_v<T, std::uint64_t>;
} // namespace detail

/** @brief 获取本次加载的原生编号。忽略顶层 cv/ref，void 无效。可并发查询。
 * 普通类型默认在本映像内有效；跨模块使用前由宿主签发、各模块绑定共同类型键。 */
template <class T> [[nodiscard]] CAORS_LOCAL type_id type_id_of() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (std::is_void_v<type>) {
    return {};
  } else if constexpr (detail::runtime_provided_type<type>) {
    constexpr auto name = compiler_type_name<type>();
    static const auto id = detail::intern_runtime_type(name.data(), name.size());
    return id;
  } else {
    auto& slot = detail::local_slot<type>;
    const auto id = slot.id.load(std::memory_order_relaxed);
    return id ? type_id{id} : detail::acquire_type(slot, false);
  }
}

/** @brief 同一 Runtime 内传递的类型凭据。双方须共享 T 的定义与 ABI。 */
template <class T> class shared_type_key {
  static_assert(std::is_same_v<T, std::remove_cvref_t<T>> && !std::is_void_v<T>);

public:
  constexpr shared_type_key() noexcept = default;
  [[nodiscard]] explicit constexpr operator bool() const noexcept { return bool(id_); }

private:
  template <class U> friend shared_type_key<U> declare_shared_type() noexcept;
  template <class U> friend type_binding bind_shared_type(shared_type_key<U>) noexcept;
  explicit constexpr shared_type_key(type_id id) noexcept : id_(id) {}
  type_id id_{};
};

/** @brief 签发本模块的共同类型键。已签发可重复取得，已私有发号则返回空键。 */
template <class T> [[nodiscard]] CAORS_LOCAL shared_type_key<T> declare_shared_type() noexcept {
  if constexpr (detail::runtime_provided_type<T>)
    return shared_type_key<T>{type_id_of<T>()};
  else
    return shared_type_key<T>{detail::acquire_type(detail::local_slot<T>, true)};
}

/** @brief 插件首次查询 T 前绑定宿主键。绑定与首次发号竞争时先成功者确定编号。 */
template <class T>
[[nodiscard]] CAORS_LOCAL type_binding bind_shared_type(shared_type_key<T> key) noexcept {
  if (!key)
    return type_binding::missing;
  if constexpr (detail::runtime_provided_type<T>)
    return type_id_of<T>() == key.id_ ? type_binding::duplicate : type_binding::conflict;
  else
    return detail::bind_type(detail::local_slot<T>, key.id_);
}

} // namespace caors::identity

namespace caors {
using identity::type_id;
using identity::type_id_of;
} // namespace caors
