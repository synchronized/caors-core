// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_FIELD_WRITER_H_
#define CAORS_SERIALIZATION_DETAIL_FIELD_WRITER_H_

#include "caors/base/error.h"
#include "caors/core/containers.h"
#include "caors/serialization/field_schema.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace caors::serialization {

/** @brief 序列化写出后端接口。 */
class CAORS_API field_writer {
public:
  field_writer() = default;
  virtual ~field_writer();

  field_writer(const field_writer&) = delete;
  field_writer& operator=(const field_writer&) = delete;
  field_writer(field_writer&&) = delete;
  field_writer& operator=(field_writer&&) = delete;

  [[nodiscard]] virtual format_features features() const noexcept = 0;
  /** @brief 开始写入对象，后续 begin_field 调用决定实际输出的字段。 */
  [[nodiscard]] virtual error begin_object() = 0;
  [[nodiscard]] virtual error begin_field(const field_schema& field) = 0;
  [[nodiscard]] virtual error begin_array(std::size_t size) = 0;
  [[nodiscard]] virtual error begin_element(std::size_t index) = 0;
  [[nodiscard]] virtual error begin_dictionary(std::size_t size);
  [[nodiscard]] virtual error begin_entry(std::size_t index);
  [[nodiscard]] virtual error begin_key();
  [[nodiscard]] virtual error end_key();
  [[nodiscard]] virtual error begin_value();
  [[nodiscard]] virtual error end_value();
  [[nodiscard]] virtual error end_entry();
  [[nodiscard]] virtual error end_dictionary();
  [[nodiscard]] virtual error write_bool(bool value) = 0;
  [[nodiscard]] virtual error write_i64(std::int64_t value) = 0;
  [[nodiscard]] virtual error write_u64(std::uint64_t value) = 0;
  [[nodiscard]] virtual error write_f64(double value) = 0;
  [[nodiscard]] virtual error write_string(std::string_view value) = 0;
  [[nodiscard]] virtual error write_null();
  [[nodiscard]] virtual error end_element() = 0;
  [[nodiscard]] virtual error end_array() = 0;
  [[nodiscard]] virtual error end_field() = 0;
  [[nodiscard]] virtual error end_object() = 0;
};

} // namespace caors::serialization

#endif
