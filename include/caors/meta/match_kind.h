// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta {

/** @brief 重载匹配结果。构造签名仅支持精确匹配。 */
enum class match_kind { none, exact, conversion, ambiguous };

} // namespace caors::meta
