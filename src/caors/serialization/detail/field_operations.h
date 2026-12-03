// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_FIELD_OPERATIONS_H_
#define CAORS_SERIALIZATION_DETAIL_FIELD_OPERATIONS_H_

#include "caors/meta/type.h"
#include "caors/serialization/detail/field_reader.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/types.h"

namespace caors::serialization::detail {

/** @brief 通过反射类型视图、指定后端和上下文序列化对象。 */
[[nodiscard]] CAORS_API error serialize(const serialization::context& context,
                                        const meta::type& type, const void* object,
                                        field_writer& writer);

/** @brief 通过反射类型视图、指定后端和上下文反序列化到对象。 */
[[nodiscard]] CAORS_API error deserialize(const serialization::context& context,
                                          const meta::type& type, void* object,
                                          field_reader& reader);

} // namespace caors::serialization::detail

#endif
