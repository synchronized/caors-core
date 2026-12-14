// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/config.h"
#include "caors/platform/build_info.h"
#include "caors/version.h"

#include <array>
#include <cstdint>
#include <string>

namespace caors::platform {

/** @brief 当前翻译单元的受控构建配置，供宿主和插件在交换 C++ 对象前逐项比较。
 * 通过双方约定的 C 入口传递字数及数据，长度或内容不同即拒绝。相等不能证明任意
 * 类型布局、运行时实例、业务协议或外部依赖兼容。此数组不能作为持久格式。
 */
constexpr auto abi_configuration = std::to_array<std::uint32_t>({
    1, // 配置格式。增删或重排字段时递增。
    k_version.major,
    k_version.minor,
    k_version.patch,
    static_cast<std::uint32_t>(target_os),
    static_cast<std::uint32_t>(target_arch),
    static_cast<std::uint32_t>(target_compiler),
    static_cast<std::uint32_t>(target_abi),
    static_cast<std::uint32_t>(target_stdlib),
    pointer_bits,
    native_endian == std::endian::little ? 1u
    : native_endian == std::endian::big  ? 2u
                                         : 0u,
    sizeof(wchar_t),
    sizeof(long),
    alignof(std::max_align_t),
    sizeof(std::string),
    alignof(std::string),
    caors::config::default_new_alignment,
    CAORS_HAS_EXCEPTIONS,
#if defined(__cpp_rtti) || defined(_CPPRTTI)
    1,
#else
    0,
#endif
#if defined(CAORS_STATIC_DEFINE)
    1,
#else
    0,
#endif
#if defined(_DLL)
    1,
#else
    0,
#endif
#if defined(_DEBUG)
    1,
#else
    0,
#endif
#if defined(NDEBUG)
    1,
#else
    0,
#endif
#if defined(__clang__)
    __clang_major__,
    __clang_minor__,
    __clang_patchlevel__,
#elif defined(__GNUC__)
    __GNUC__,
    __GNUC_MINOR__,
    __GNUC_PATCHLEVEL__,
#else
    0,
    0,
    0,
#endif
#if defined(_MSC_FULL_VER)
    _MSC_FULL_VER,
#elif defined(__GXX_ABI_VERSION)
    __GXX_ABI_VERSION,
#else
    0,
#endif
#if defined(_MSVC_STL_VERSION)
    _MSVC_STL_VERSION,
    _ITERATOR_DEBUG_LEVEL,
#elif defined(_LIBCPP_VERSION)
    _LIBCPP_VERSION,
    _LIBCPP_ABI_VERSION,
#elif defined(__GLIBCXX__)
    __GLIBCXX__,
    _GLIBCXX_USE_CXX11_ABI,
#else
    0,
    0,
#endif
#if defined(_GLIBCXX_DEBUG)
    1,
#else
    0,
#endif
});
} // namespace caors::platform
