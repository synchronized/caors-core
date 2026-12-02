// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/base/export.h"

namespace caors::meta {
class registry_builder;
}

namespace caors::serialization {

/** @brief 在未发布的注册代中登记 Math 公开的浮点与整数别名的版本 1 字段记录。
 *
 * 每个不同的原生类型使用独立的稳定 GUID。向量与四元数使用具名分量，矩阵按列号保存定长列序列。首次冲突或失败时返回错误，
 * 此前成功的类型仍在构建器中；调用方应舍弃该构建器。
 */
[[nodiscard]] CAORS_API error register_math_records(meta::registry_builder& builder);

} // namespace caors::serialization
