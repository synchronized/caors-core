// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_TYPES_H_
#define CAORS_SERIALIZATION_TYPES_H_

#include "caors/base/string_name.h"
#include "caors/core/value/value.h"
#include "caors/result.h"

namespace caors::serialization {

/** @brief 兼容 Reader 识别多态封装的字段名；空值分别使用 `$type` 和 `$value`。 */
struct polymorphic_options {
  string_name type_field{};
  string_name value_field{};
};

/** @brief 序列化中间值构造结果。 */
using value_result = result<core::value>;

} // namespace caors::serialization

#endif
