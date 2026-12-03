// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_SCHEMA_REGISTRATION_H_
#define CAORS_SERIALIZATION_SCHEMA_REGISTRATION_H_

#include "caors/error.h"
#include "caors/meta/type.h"
#include "caors/serialization/field_schema.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization::detail {
/** @brief 提交时编译旧字段回调使用的属性绑定，配置列表只在本次调用期间借用。 */
[[nodiscard]] CAORS_API error prepare_registered_fields(const meta::type& owner,
                                                        std::span<const field_schema> fields,
                                                        meta::metadata_set& annotations);
} // namespace caors::serialization::detail

#endif
