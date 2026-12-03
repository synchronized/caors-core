// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_CODEC_OPS_H_
#define CAORS_SERIALIZATION_CODEC_OPS_H_

#include "caors/base/export.h"
#include "caors/core/value/value.h"
#include "caors/error.h"
#include "caors/meta/value/any_ref_fwd.h"
#include "caors/result.h"

namespace caors::meta {
class any;
} // namespace caors::meta

namespace caors::serialization {

struct context;
class field_reader;
class field_writer;

/** @brief codec 解码前必须由调用上下文满足的外部条件。 */
enum class decode_requirement {
  none,
  borrowed_storage,
  caller_buffer,
  reference_resolver,
  object_graph,
};

/** @brief 单个类型的序列化 codec 操作表。 */
struct codec_ops {
  using write_fn = error (*)(const serialization::context& context, field_writer& writer,
                             const meta::any& data);
  using write_ref_fn = error (*)(const serialization::context& context, field_writer& writer,
                                 const meta::any_ref& data);
  using read_fn = error (*)(const serialization::context& context, field_reader& reader,
                            const meta::any_ref& target);
  using value_fn = result<core::value> (*)(const serialization::context& context,
                                           const meta::any& data);
  using value_ref_fn = result<core::value> (*)(const serialization::context& context,
                                               const meta::any_ref& data);

  write_fn write = nullptr;
  write_ref_fn write_ref = nullptr;
  read_fn read = nullptr;
  value_fn make_value = nullptr;
  value_ref_fn make_value_ref = nullptr;
  decode_requirement requirement = decode_requirement::none;

  [[nodiscard]] constexpr bool can_write() const noexcept { return write || write_ref; }
  [[nodiscard]] constexpr bool can_read() const noexcept { return read != nullptr; }
  [[nodiscard]] constexpr bool can_make_value() const noexcept {
    return make_value || make_value_ref;
  }
  [[nodiscard]] constexpr bool valid() const noexcept {
    return can_write() || can_read() || can_make_value();
  }
};

/** @brief 为旧字段序列化显式选择按位置读写 pair 或 tuple 的固定长度数组格式。 */
[[nodiscard]] CAORS_API codec_ops positional_codec() noexcept;

} // namespace caors::serialization

#endif
