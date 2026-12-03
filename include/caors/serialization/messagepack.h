// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_MESSAGEPACK_H_
#define CAORS_SERIALIZATION_MESSAGEPACK_H_

#include "caors/serialization/bytes.h"
#include "caors/serialization/detail/direct_writer.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/types.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace caors::serialization {

/** @brief MessagePack DOM 解析限制。 */
struct messagepack_options {
  /** @brief 允许的最大容器嵌套深度；0 表示不限制。 */
  std::uint32_t max_parse_depth = 64;
  /** @brief 单个字符串允许的最大字节数；0 表示不限制。 */
  std::size_t max_string_size = 64U * 1024U * 1024U;
  /** @brief 单个数组或 map 允许的最大元素数量；0 表示不限制。 */
  std::size_t max_container_size = 16U * 1024U * 1024U;
};

/** @brief 将通用 serialization writer 事件编码为标准 MessagePack。 */
class CAORS_API messagepack_field_writer final : public field_writer {
public:
  messagepack_field_writer();
  /** @brief 使用指定 scratch 资源构造 writer；为空时使用线程局部 scratch 资源。 */
  explicit messagepack_field_writer(memory_resource* scratch_resource);
  explicit messagepack_field_writer(byte_buffer& output,
                                    memory_resource* scratch_resource = nullptr);
  ~messagepack_field_writer() override;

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

/** @brief 将 DOM 值编码为标准 MessagePack 字节。 */
[[nodiscard]] CAORS_API byte_buffer_result
encode_messagepack(const core::value& value, memory_resource* result_resource = nullptr);

/** @brief 将完整根值解析为不可变值。字符串键映射成为记录，重复名称或不可表示的键返回错误。
 * scratch_resource 仅用于本次解析，返回值独立拥有载荷。
 */
[[nodiscard]] CAORS_API value_result parse_messagepack(std::span<const std::byte> bytes,
                                                       messagepack_options options = {},
                                                       memory_resource* scratch_resource = nullptr);

/** @brief 将冻结计划的普通记录、位置序列和标量直接写入 MessagePack。 */
class messagepack_writer final : public detail::direct_writer<messagepack_field_writer> {
public:
  explicit messagepack_writer(memory_resource* scratch = nullptr)
      : direct_writer(scratch, scratch) {}
  explicit messagepack_writer(byte_buffer& output, memory_resource* scratch = nullptr)
      : direct_writer(scratch, output, scratch) {}
  [[nodiscard]] const byte_buffer& bytes() const noexcept { return backend_.bytes(); }
};

} // namespace caors::serialization

#endif
