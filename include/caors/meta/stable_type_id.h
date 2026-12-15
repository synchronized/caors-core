// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"

// 过渡入口与 Identity 共用同一个类型、声明查询和散列实现。
namespace caors::meta {
using caors::declared_stable_type_id;
using caors::stable_type_id;
} // namespace caors::meta
