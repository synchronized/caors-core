// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/detail/compiler_type_name.hpp"
#include "caors/base/export.h"

#include "caors/base/native_identity.h"
#include <cstddef>
#include <exception>
#include <type_traits>

namespace caors::base {

namespace detail {
/** 首次注册复制名称；共享 Base 集中分配，不以名称 hash 作为身份。
 * 空名、分配失败及计数耗尽属于不可恢复的类型初始化错误。 */
[[nodiscard]] CAORS_API type_id intern_runtime_type(const char* name, std::size_t length) noexcept;
}
/** 相同工具链、ABI 和 ODR 定义的命名类型跨模块合并；去除顶层 cv/ref，void 返回无效 ID。
 * 显式共享声明沿用已校验的共享编号；其余类型以编译器名称登记。匿名或局部类型不得作为跨模块契约。同名不同定义违反
 * ODR，不由注册表判断布局兼容性。 */
template <class T> [[nodiscard]] type_id runtime_type_of() noexcept {
  using type = std::remove_cvref_t<T>;
  if constexpr (std::is_void_v<type>)
    return {};
  else if constexpr (shared_native_type<type>) {
    static const type_id id = [] {
      const auto registered = type_id_of<type>();
      if (!registered)
        std::terminate();
      return *registered;
    }();
    return id;
  } else {
    constexpr auto name = detail::compiler_type_name<type>();
    static const auto id = detail::intern_runtime_type(name.data(), name.size());
    return id;
  }
}

} // namespace caors::base

namespace caors {
using base::runtime_type_of;
} // namespace caors
