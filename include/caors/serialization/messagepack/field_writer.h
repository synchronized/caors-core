// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/bytes.h"
#include "caors/serialization/detail/field_writer.h"
#include <memory>

namespace caors::serialization::messagepack {

/** @brief 将通用 serialization writer 事件编码为标准 MessagePack。 */
class CAORS_API field_writer final : public serialization::field_writer {
public:
  field_writer();
  /** @brief 使用指定 scratch 资源构造 writer；为空时使用线程局部 scratch 资源。 */
  explicit field_writer(caors::memory::memory_resource* scratch_resource);
  explicit field_writer(byte_buffer& output,
                        caors::memory::memory_resource* scratch_resource = nullptr);
  ~field_writer() override;

  [[nodiscard]] format_features features() const noexcept override;
  [[nodiscard]] error begin_object() override;
  /** @brief 按文本字段名写出，无需驻留名称。 */
  [[nodiscard]] error named_field(std::string_view name);
  [[nodiscard]] error write_f32(float value);
  [[nodiscard]] error begin_field(const field_schema& field) override;
  [[nodiscard]] error begin_array(std::size_t size) override;
  [[nodiscard]] error begin_element(std::size_t index) override;
  [[nodiscard]] error begin_dictionary(std::size_t size) override;
  [[nodiscard]] error begin_entry(std::size_t index) override;
  [[nodiscard]] error begin_key() override;
  [[nodiscard]] error end_key() override;
  [[nodiscard]] error begin_value() override;
  [[nodiscard]] error end_value() override;
  [[nodiscard]] error end_entry() override;
  [[nodiscard]] error end_dictionary() override;
  [[nodiscard]] error write_bool(bool value) override;
  [[nodiscard]] error write_i64(std::int64_t value) override;
  [[nodiscard]] error write_u64(std::uint64_t value) override;
  [[nodiscard]] error write_f64(double value) override;
  [[nodiscard]] error write_string(std::string_view value) override;
  [[nodiscard]] error write_null() override;
  [[nodiscard]] error end_element() override;
  [[nodiscard]] error end_array() override;
  [[nodiscard]] error end_field() override;
  [[nodiscard]] error end_object() override;

  /** @brief 返回当前根值编码后的字节。 */
  [[nodiscard]] const byte_buffer& bytes() const noexcept;
  /** @brief 清空输出和未完成的 writer 状态。 */
  void reset();

private:
  class implementation;
  std::unique_ptr<implementation> implementation_;
};

} // namespace caors::serialization::messagepack
