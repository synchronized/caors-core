// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_OPERATIONS_H_
#define CAORS_SERIALIZATION_OPERATIONS_H_

#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/serialization/bytes.h"
#include "caors/serialization/codec.h"
#include "caors/serialization/detail/operations.h"
#include "caors/serialization/detail/scratch_memory.h"
#include "caors/serialization/dom_reader.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json_reader.h"
#include "caors/serialization/json_writer.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_io.h"
#include "caors/serialization/schema_query.h"
#include "caors/serialization/writer.h"

#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::serialization {

/** @brief 把运行期 C++ 值转换为序列化中间值。 */
[[nodiscard]] CAORS_API value_result to_value(const any& data);

/** @brief 把运行期 C++ 引用转换为序列化中间值。不可拷贝引用会返回不支持。 */
[[nodiscard]] CAORS_API value_result to_value(const any_ref& data);

namespace detail {

template <typename T>
[[nodiscard]] meta::type find_registered_type(const serialization::context& context) {
  return caors::meta::find<T>(context.effective_type_context());
}

} // namespace detail

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象写入指定后端。 */
template <typename T> [[nodiscard]] error serialize(const T& object, writer& writer) {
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
                              writer& writer) {
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::serialize(context, type, &object, writer);
}

/** @brief 将不可变值写入指定后端。 */
[[nodiscard]] CAORS_API error write_value_to(writer& writer, const core::value& value);

/** @brief 解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text);

/** @brief 按格式选项解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options);

/** @brief 在指定暂存资源上解析；记录、序列和字符串的结果独立于该资源。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options,
                                                memory_resource* scratch_resource);

namespace detail {

template <typename T>
[[nodiscard]] error read_dom_value_from(const serialization::context& context, T& object,
                                        const core::value& value) {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;
  const meta::type type = find_registered_type<value_type>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::read_value(context, type, &object, value);
}

template <typename T>
[[nodiscard]] error read_json_text_from(const serialization::context& context, T& object,
                                        std::string_view text, json_options options) {
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;

  if (context.config.schema.unknown_fields != unknown_field_policy::ignore) {
    value_result value = parse_json(text, options, context.effective_scratch_resource());
    if (value.failed()) {
      return value.error();
    }

    return read_dom_value_from(context, object, *value);
  }

  scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  serialization::json_reader reader{text, options, scratch_scope.resource()};
  if (context.config.schema.missing_fields != missing_field_policy::reject) {
    if (auto status = reader.validate())
      return status;
  }
  const meta::type type = find_registered_type<value_type>(context);
  if (!type.registered())
    return {errc::missing_type};
  return deserialize(context, type, &object, reader);
}

} // namespace detail

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象从指定后端读入。 */
template <typename T> [[nodiscard]] error deserialize(T& object, reader& reader) {
  serialization::context context{};
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::deserialize(context, type, &object, reader);
}

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象按上下文从指定后端读入。 */
template <typename T>
[[nodiscard]] error deserialize(const serialization::context& context, T& object, reader& reader) {
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return {errc::missing_type};
  }

  return detail::deserialize(context, type, &object, reader);
}

/** @brief 按上下文从不可变值读回对象。 */
template <typename T>
[[nodiscard]] error read_value_from(const serialization::context& context, T& object,
                                    const core::value& value) {
  return detail::read_dom_value_from(context, object, value);
}

/** @brief 从不可变值读回对象。 */
template <typename T> [[nodiscard]] error read_value_from(T& object, const core::value& value) {
  return read_value_from(serialization::context{}, object, value);
}

/** @brief 从 JSON 文本读回对象。 */
template <typename T> [[nodiscard]] error read_json_from(T& object, std::string_view text) {
  return detail::read_json_text_from(serialization::context{}, object, text, {});
}

/** @brief 按上下文从 JSON 文本读回对象。 */
template <typename T>
[[nodiscard]] error read_json_from(const serialization::context& context, T& object,
                                   std::string_view text) {
  return detail::read_json_text_from(context, object, text, {});
}

/** @brief 按 JSON 格式选项从 JSON 文本读回对象。 */
template <typename T>
[[nodiscard]] error read_json_from(T& object, std::string_view text, json_options options) {
  return detail::read_json_text_from(serialization::context{}, object, text, options);
}

/** @brief 按上下文和 JSON 格式选项从 JSON 文本读回对象。 */
template <typename T>
[[nodiscard]] error read_json_from(const serialization::context& context, T& object,
                                   std::string_view text, json_options options) {
  return detail::read_json_text_from(context, object, text, options);
}

/** @brief 把已注册序列化和 meta 字段信息的 C++ 对象转换为不可变值。 */
template <typename T> [[nodiscard]] value_result to_value(const T& object) {
  serialization::context context{};
  const meta::type type = detail::find_registered_type<T>(context);
  if (!type.registered()) {
    return caors::unexpected{caors::error{errc::missing_type}};
  }

  return detail::to_serialization_value(context, type, &object);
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

/** @brief 把对象写入简单文本 buffer。 */
template <typename T> [[nodiscard]] error write_text_to(const T& object, string& output) {
  serialization::text_writer writer{output};
  return serialize(object, writer);
}

/** @brief 按上下文把对象写入简单文本 buffer。 */
template <typename T>
[[nodiscard]] error write_text_to(const serialization::context& context, const T& object,
                                  string& output) {
  serialization::text_writer writer{output};
  return serialize(context, object, writer);
}

/** @brief 把对象转换为简单文本。 */
template <typename T> [[nodiscard]] serialization_text_result to_text(const T& object) {
  string output;
  const error status = write_text_to(object, output);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 按上下文把对象转换为简单文本。 */
template <typename T>
[[nodiscard]] serialization_text_result to_text(const serialization::context& context,
                                                const T& object) {
  string output;
  const error status = write_text_to(context, object, output);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 把对象写入 JSON buffer。 */
template <typename T> [[nodiscard]] error write_json_to(const T& object, string& output) {
  serialization::json_writer writer{output};
  return serialize(object, writer);
}

/** @brief 按 JSON 格式选项把对象写入 JSON buffer。 */
template <typename T>
[[nodiscard]] error write_json_to(const T& object, string& output, json_options options) {
  serialization::json_writer writer{output, options};
  return serialize(object, writer);
}

/** @brief 按上下文把对象写入 JSON buffer。 */
template <typename T>
[[nodiscard]] error write_json_to(const serialization::context& context, const T& object,
                                  string& output) {
  detail::scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  serialization::json_writer writer{output, {}, scratch_scope.resource()};
  return serialize(context, object, writer);
}

/** @brief 按上下文和 JSON 格式选项把对象写入 JSON buffer。 */
template <typename T>
[[nodiscard]] error write_json_to(const serialization::context& context, const T& object,
                                  string& output, json_options options) {
  detail::scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  serialization::json_writer writer{output, options, scratch_scope.resource()};
  return serialize(context, object, writer);
}

/** @brief 把对象转换为 JSON 字符串。 */
template <typename T> [[nodiscard]] serialization_text_result to_json(const T& object) {
  string output;
  const error status = write_json_to(object, output);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 按 JSON 格式选项把对象转换为 JSON 字符串。 */
template <typename T>
[[nodiscard]] serialization_text_result to_json(const T& object, json_options options) {
  string output;
  const error status = write_json_to(object, output, options);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 按上下文把对象转换为 JSON 字符串。 */
template <typename T>
[[nodiscard]] serialization_text_result to_json(const serialization::context& context,
                                                const T& object) {
  string output;
  const error status = write_json_to(context, object, output);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 按上下文和 JSON 格式选项把对象转换为 JSON 字符串。 */
template <typename T>
[[nodiscard]] serialization_text_result to_json(const serialization::context& context,
                                                const T& object, json_options options) {
  string output;
  const error status = write_json_to(context, object, output, options);
  if (status) {
    return caors::unexpected{status};
  }

  return output;
}

/** @brief 把对象编码为 MessagePack 字节。 */
template <typename T> [[nodiscard]] byte_buffer_result to_messagepack(const T& object) {
  byte_buffer output = make_byte_buffer();
  messagepack_writer writer{output};
  const error status = serialize(object, writer);
  if (status) {
    return caors::unexpected{status};
  }
  return output;
}

/** @brief 按上下文把对象编码为 MessagePack 字节。 */
template <typename T>
[[nodiscard]] byte_buffer_result to_messagepack(const serialization::context& context,
                                                const T& object) {
  byte_buffer output = make_byte_buffer(context.effective_result_resource());
  messagepack_writer writer{output, context.effective_scratch_resource()};
  const error status = serialize(context, object, writer);
  if (status) {
    return caors::unexpected{status};
  }
  return output;
}

/** @brief 按上下文从一个完整 MessagePack 根值读回对象。 */
template <typename T>
[[nodiscard]] error read_messagepack_from(const serialization::context& context, T& object,
                                          std::span<const std::byte> bytes,
                                          messagepack_options options = {}) {
  if (context.config.schema.unknown_fields == unknown_field_policy::ignore) {
    return detail::read_indexed_messagepack(context, detail::find_registered_type<T>(context),
                                            &object, bytes, options);
  }
  value_result value = parse_messagepack(bytes, options, context.effective_scratch_resource());
  return value.failed() ? value.error() : read_value_from(context, object, *value);
}

/** @brief 从一个完整 MessagePack 根值读回对象。 */
template <typename T>
[[nodiscard]] error read_messagepack_from(T& object, std::span<const std::byte> bytes,
                                          messagepack_options options = {}) {
  return read_messagepack_from(serialization::context{}, object, bytes, options);
}

} // namespace caors::serialization

namespace caors {

using serialization::deserialize;
using serialization::read_json_from;
using serialization::read_messagepack_from;
using serialization::read_value_from;
using serialization::serialize;
using serialization::to_json;
using serialization::to_messagepack;
using serialization::to_value;

} // namespace caors

#endif
