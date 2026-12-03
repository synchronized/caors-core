// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_OPERATIONS_H_
#define CAORS_SERIALIZATION_OPERATIONS_H_

#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/serialization/bytes.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/detail/operations.h"
#include "caors/serialization/detail/scratch_memory.h"
#include "caors/serialization/dom_reader.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json_reader.h"
#include "caors/serialization/json_writer.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_io.h"
#include "caors/serialization/schema_query.h"

#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::serialization {

namespace detail {

template <typename T>
[[nodiscard]] meta::type find_registered_type(const serialization::context& context) {
  return caors::meta::find<T>(context.effective_type_context());
}

} // namespace detail

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象写入指定后端。 */
template <typename T> [[nodiscard]] error serialize(const T& object, field_writer& writer) {
  serialization::context context{};
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::serialize(context, type, &object, writer);
}

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象按上下文写入指定后端。 */
template <typename T>
[[nodiscard]] error serialize(const serialization::context& context, const T& object,
                              field_writer& writer) {
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::serialize(context, type, &object, writer);
}

/** @brief 将不可变值写入指定后端。 */
[[nodiscard]] CAORS_API error write_value_to(field_writer& writer, const core::value& value);

/** @brief 解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text);

/** @brief 按格式选项解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options);

/** @brief 在指定暂存资源上解析；记录、序列和字符串的结果独立于该资源。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options,
                                                memory_resource* scratch_resource);

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象从指定后端读入。 */
template <typename T> [[nodiscard]] error deserialize(T& object, field_reader& reader) {
  serialization::context context{};
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::deserialize(context, type, &object, reader);
}

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象按上下文从指定后端读入。 */
template <typename T>
[[nodiscard]] error deserialize(const serialization::context& context, T& object,
                                field_reader& reader) {
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::deserialize(context, type, &object, reader);
}

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象按上下文转换为不可变值。 */
template <typename T>
[[nodiscard]] value_result to_value(const serialization::context& context, const T& object) {
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return caors::unexpected{caors::error{errc::missing_type}};
  }

  return detail::to_serialization_value(context, type, &object);
}

} // namespace caors::serialization

namespace caors {

using serialization::deserialize;
using serialization::read_json_from;
using serialization::read_messagepack_from;
using serialization::serialize;
using serialization::to_json;
using serialization::to_messagepack;
using serialization::to_value;

} // namespace caors

#endif
