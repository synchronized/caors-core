// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_FIELD_READER_H_
#define CAORS_SERIALIZATION_DETAIL_FIELD_READER_H_

#include "caors/base/result.h"
#include "caors/base/type_guid.h"
#include "caors/core/containers.h"
#include "caors/serialization/field_schema.h"
#include "caors/serialization/types.h"

#include <cstdint>

namespace caors::serialization {

/** @brief 序列化读入后端接口。 */
class CAORS_API field_reader {
public:
  field_reader() = default;
  virtual ~field_reader();

  field_reader(const field_reader&) = delete;
  field_reader& operator=(const field_reader&) = delete;
  field_reader(field_reader&&) = delete;
  field_reader& operator=(field_reader&&) = delete;

  [[nodiscard]] virtual format_features features() const noexcept = 0;
  /** @brief 进入当前对象；字段数仅提示暂存容量，输入可包含更多或更少的成员。 */
  [[nodiscard]] virtual error begin_object(std::size_t field_count_hint = 0) = 0;
  /** @brief 枚举当前对象的实际输入字段。名称借用至 end_object，越界返回 not_found。 */
  [[nodiscard]] virtual result<std::string_view> field_name_at(std::size_t index) const;
  [[nodiscard]] virtual error begin_field(const field_schema& field) = 0;
  [[nodiscard]] virtual error begin_array(std::size_t& size) = 0;
  [[nodiscard]] virtual error begin_element(std::size_t index) = 0;
  [[nodiscard]] virtual error begin_dictionary(std::size_t& size);
  [[nodiscard]] virtual error begin_entry(std::size_t index);
  [[nodiscard]] virtual error begin_key();
  [[nodiscard]] virtual error end_key();
  [[nodiscard]] virtual error begin_value();
  [[nodiscard]] virtual error end_value();
  [[nodiscard]] virtual error end_entry();
  [[nodiscard]] virtual error end_dictionary();
  [[nodiscard]] virtual error read_bool(bool& value) = 0;
  [[nodiscard]] virtual error read_i64(std::int64_t& value) = 0;
  [[nodiscard]] virtual error read_u64(std::uint64_t& value) = 0;
  [[nodiscard]] virtual error read_f64(double& value) = 0;
  [[nodiscard]] virtual error read_string(string& value) = 0;
  [[nodiscard]] virtual bool is_null() const noexcept;
  [[nodiscard]] virtual bool
  is_polymorphic_envelope(const polymorphic_options& options) const noexcept;
  [[nodiscard]] virtual error read_polymorphic_type_guid(const polymorphic_options& options,
                                                         type_guid& value);
  [[nodiscard]] virtual error begin_polymorphic_value(const polymorphic_options& options);
  [[nodiscard]] virtual error end_polymorphic_value();
  [[nodiscard]] virtual error end_element() = 0;
  [[nodiscard]] virtual error end_array() = 0;
  [[nodiscard]] virtual error end_field() = 0;
  [[nodiscard]] virtual error end_object() = 0;
};

} // namespace caors::serialization

#endif
