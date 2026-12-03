// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_OPERATIONS_H_
#define CAORS_SERIALIZATION_DETAIL_OPERATIONS_H_

#include "caors/meta/type.h"
#include "caors/serialization/reader.h"
#include "caors/serialization/types.h"
#include "caors/serialization/writer.h"

namespace caors::serialization {
struct messagepack_options;
}

namespace caors::serialization::detail {

/** @brief 按字段名或元素下标从已校验的 MessagePack 输入读入原生对象。 */
[[nodiscard]] CAORS_API error read_indexed_messagepack(const serialization::context& context,
                                                      const meta::type& type, void* target,
                                                      std::span<const std::byte> bytes,
                                                      messagepack_options options);

/** @brief 通过反射类型视图、指定后端和上下文序列化对象。 */
[[nodiscard]] CAORS_API error serialize(const serialization::context& context,
                                        const meta::type& type, const void* object, writer& writer);

/** @brief 通过反射类型视图、指定后端和上下文反序列化到对象。 */
[[nodiscard]] CAORS_API error deserialize(const serialization::context& context,
                                          const meta::type& type, void* object, reader& reader);

/** @brief 使用已绑定字段检查未知成员，再将不可变值读入目标。 */
[[nodiscard]] CAORS_API error read_value(const serialization::context& context,
                                         const meta::type& type, void* object,
                                         const core::value& value);

/** @brief 通过反射类型视图和上下文构造序列化中间值。 */
[[nodiscard]] CAORS_API value_result to_serialization_value(const serialization::context& context,
                                                            const meta::type& type,
                                                            const void* object);

} // namespace caors::serialization::detail

#endif
