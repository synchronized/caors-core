// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

namespace caors::platform {

/** @brief 可用于选择已编译实现的基础指令集。 */
enum class cpu_feature { sse2, avx, avx2, neon, wasm_simd128 };
/** @brief 只有 supported 允许选择对应实现。 */
enum class support_status { unknown, unsupported, supported };

/** @brief 首次查询缓存目标架构及操作系统可用的指令集，可跨线程读取。Web 依据模块编译配置。 */
[[nodiscard]] CAORS_API support_status query_support(cpu_feature feature) noexcept;

} // namespace caors::platform
