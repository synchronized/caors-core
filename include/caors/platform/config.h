// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/platform/detection.h"

// Web 单线程基线不提供后台线程或原生动态模块。
#if CAORS_PLATFORM_WEB
#define CAORS_HAS_BACKGROUND_THREADS 0
#define CAORS_HAS_DYNAMIC_LIBRARIES 0
#else
#define CAORS_HAS_BACKGROUND_THREADS 1
#define CAORS_HAS_DYNAMIC_LIBRARIES 1
#endif

namespace caors::config {

/** @brief 当前目标是否支持库提供的后台线程。 */
inline constexpr bool has_background_threads = CAORS_HAS_BACKGROUND_THREADS != 0;
/** @brief 当前目标是否支持原生动态库加载。 */
inline constexpr bool has_dynamic_libraries = CAORS_HAS_DYNAMIC_LIBRARIES != 0;

} // namespace caors::config
