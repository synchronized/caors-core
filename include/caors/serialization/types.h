// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_TYPES_H_
#define CAORS_SERIALIZATION_TYPES_H_

#include "caors/core/value/value.h"
#include "caors/result.h"

namespace caors::serialization {

/** @brief 序列化中间值构造结果。 */
using value_result = result<core::value>;

} // namespace caors::serialization

#endif
