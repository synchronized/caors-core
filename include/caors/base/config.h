// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <cstddef>

/** @brief 当前编译配置支持 C++ 异常时为 1。 */
#if defined(CAORS_FORCE_DISABLE_EXCEPTIONS)
#define CAORS_HAS_EXCEPTIONS 0
#elif defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#define CAORS_HAS_EXCEPTIONS 1
#else
#define CAORS_HAS_EXCEPTIONS 0
#endif

namespace caors::config {

/** @brief 当前编译单元是否启用异常。 */
inline constexpr bool has_exceptions = CAORS_HAS_EXCEPTIONS != 0;

/** @brief 普通 new 保证的默认对齐。 */
#if defined(__STDCPP_DEFAULT_NEW_ALIGNMENT__)
inline constexpr std::size_t default_new_alignment = __STDCPP_DEFAULT_NEW_ALIGNMENT__;
#else
inline constexpr std::size_t default_new_alignment = alignof(std::max_align_t);
#endif

} // namespace caors::config
