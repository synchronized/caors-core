// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/platform/detection.h"

#include <bit>
#include <climits>
#include <cstddef>
#include <version>

namespace caors::platform {

/** @brief 当前二进制面向的系统，交叉编译时描述目标。 */
enum class operating_system { unknown, web, windows, android, linux_os, ios, macos };
/** @brief 编译目标的指令架构。 */
enum class architecture { unknown, wasm64, wasm32, arm64, arm32, x86_64, x86, riscv64, riscv32 };
/** @brief 解析翻译单元的编译器前端。 */
enum class compiler { unknown, msvc, gcc, clang, apple_clang };
/** @brief 当前翻译单元使用的 C++ ABI 家族。 */
enum class cpp_abi { unknown, msvc, itanium };
/** @brief 当前翻译单元使用的标准库。 */
enum class standard_library { unknown, msvc_stl, libstdcxx, libcxx };

/** @brief 当前编译目标的操作系统。 */
inline constexpr auto target_os = static_cast<operating_system>(CAORS_PLATFORM_ID);
/** @brief 当前编译目标的架构。 */
inline constexpr auto target_arch = static_cast<architecture>(CAORS_ARCH_ID);
/** @brief 编译器前端，clang-cl 使用 clang。 */
inline constexpr auto target_compiler =
#if defined(__apple_build_version__) && defined(__clang__)
    compiler::apple_clang;
#elif defined(__clang__)
    compiler::clang;
#elif defined(_MSC_VER)
    compiler::msvc;
#elif defined(__GNUC__)
    compiler::gcc;
#else
    compiler::unknown;
#endif

/** @brief 编译目标的 C++ ABI，clang-cl 使用 msvc。 */
inline constexpr auto target_abi =
#if defined(_MSC_VER)
    cpp_abi::msvc;
#elif defined(__GXX_ABI_VERSION)
    cpp_abi::itanium;
#else
    cpp_abi::unknown;
#endif

/** @brief 标准库由其头文件标识，与前端独立探测。 */
inline constexpr auto target_stdlib =
#if defined(_MSVC_STL_VERSION)
    standard_library::msvc_stl;
#elif defined(_LIBCPP_VERSION)
    standard_library::libcxx;
#elif defined(__GLIBCXX__)
    standard_library::libstdcxx;
#else
        standard_library::unknown;
#endif

/** @brief 目标的本机字节序。 */
inline constexpr auto native_endian = std::endian::native;
/** @brief 目标指针宽度，单位为位。 */
inline constexpr std::size_t pointer_bits = sizeof(void*) * CHAR_BIT;

} // namespace caors::platform
