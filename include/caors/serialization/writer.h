// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/error.h"
#include "caors/serialization/types.h"

#include <memory>

namespace caors::serialization {

/** @brief 格式无关的逻辑写出事件。一次调用写一个根，容器须声明准确数量。
 * field、key、element_identity 后跟对应的值；位置序列和集合直接写元素。写入失败后丢弃本次输出。
 */
class writer {
public:
  virtual ~writer() = default;
  [[nodiscard]] virtual error write_null() = 0;
  [[nodiscard]] virtual error write_bool(bool) = 0;
  [[nodiscard]] virtual error write_i64(std::int64_t) = 0;
  [[nodiscard]] virtual error write_u64(std::uint64_t) = 0;
  [[nodiscard]] virtual error write_f32(float) = 0;
  [[nodiscard]] virtual error write_f64(double) = 0;
  [[nodiscard]] virtual error write_guid(caors::guid) = 0;
  [[nodiscard]] virtual error write_string(std::string_view) = 0;
  [[nodiscard]] virtual error write_binary(std::span<const std::byte>) = 0;
  [[nodiscard]] virtual error begin_record(caors::guid type, std::size_t count) = 0;
  [[nodiscard]] virtual error field(std::string_view name) = 0;
  [[nodiscard]] virtual error end_record() = 0;
  [[nodiscard]] virtual error begin_sequence(caors::sequence_mode mode, std::size_t count) = 0;
  [[nodiscard]] virtual error element_identity(caors::guid id) = 0;
  [[nodiscard]] virtual error end_sequence() = 0;
  [[nodiscard]] virtual error begin_map(std::size_t count) = 0;
  [[nodiscard]] virtual error key(const caors::value& key) = 0;
  [[nodiscard]] virtual error end_map() = 0;
  [[nodiscard]] virtual error begin_tagged(caors::value_tag tag) = 0;
  [[nodiscard]] virtual error end_tagged() = 0;
  /** @brief 开始集合，随后写入 count 个唯一键标量。 */
  [[nodiscard]] virtual error begin_set(std::size_t) { return errc::unsupported; }
  /** @brief 结束集合。 */
  [[nodiscard]] virtual error end_set() { return errc::unsupported; }
};

/** @brief 接受一个根的逻辑事件，严格验证顺序、数量和预算。finish 成功后结果独立拥有数据。 */
class CAORS_API value_writer final {
public:
  explicit value_writer(execution_options options = {});
  ~value_writer();
  [[nodiscard]] writer& events() noexcept;
  [[nodiscard]] result<caors::value, plan_error> finish();

private:
  struct implementation;
  std::unique_ptr<implementation> data_;
};

} // namespace caors::serialization
