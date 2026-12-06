// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/compiler_type_name.h"
#include "caors/base/export.h"

#if defined(CAORS_P03_META_DOMAIN)
#include "p03_module_domain.h"
#endif

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace caors::base {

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

namespace detail {
/** 首次注册复制名称；共享 Base 集中分配，不以名称 hash 作为身份。
 * 空名、分配失败及计数耗尽属于不可恢复的类型初始化错误。 */
[[nodiscard]] CAORS_API type_id intern_runtime_type(const char* name, std::size_t length) noexcept;
}
/** @brief 获取当前 Runtime 的原生类型编号。忽略顶层 cv/ref，void 返回无效编号。
 * 共享同一 Runtime 的模块须使用兼容工具链、ABI 和一致的命名类型定义。
 * 局部和匿名类型仅供本模块使用。编号仅在本进程有效。
 */
#if defined(CAORS_P03_META_DOMAIN)
template <class T> [[nodiscard]] CAORS_LOCAL type_id type_id_of() noexcept {
  return type_id{p03::module_domain().query<T>()};
}
#else
template <class T> [[nodiscard]] type_id type_id_of() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (std::is_void_v<type>)
    return {};
  else {
    constexpr auto name = compiler_type_name<type>();
    static const auto id = detail::intern_runtime_type(name.data(), name.size());
    return id;
  }
}

#endif

} // namespace caors::base

namespace caors {
using base::type_id;
using base::type_id_of;
} // namespace caors
