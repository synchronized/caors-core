// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_ASSERT_H_
#define CAORS_BASE_ASSERT_H_

#include "caors/export.h"

#include <source_location>

namespace caors::base {

/** @brief 将消息及调用位置写入标准错误并终止进程。消息为以零结尾的借用字符串。 */
[[noreturn]] CAORS_API void
fatal(const char* message, std::source_location where = std::source_location::current()) noexcept;

namespace detail {
CAORS_API bool verify_failed(const char* expression,
                             std::source_location where = std::source_location::current()) noexcept;
} // namespace detail
} // namespace caors::base

/** @brief 诊断内部不变量。定义 NDEBUG 时跳过求值，否则失败时终止进程。 */
#ifdef NDEBUG
#define CAORS_ASSERT(expression) static_cast<void>(0)
#else
#define CAORS_ASSERT(expression)                                                                   \
  (static_cast<bool>(expression) ? static_cast<void>(0)                                            \
                                 : ::caors::base::fatal("CAORS_ASSERT(" #expression ")"))
#endif

/** @brief 在所有配置中求值一次，失败时报告调用位置并返回 false。 */
#define CAORS_VERIFY(expression)                                                                   \
  (static_cast<bool>(expression) ? true : ::caors::base::detail::verify_failed(#expression))

/** @brief 输出消息与调用位置后调用 std::terminate。 */
#define CAORS_FATAL(message) ::caors::base::fatal(message)

#endif
