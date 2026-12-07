// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/json/options.h"

namespace caors::serialization::json {

/** @brief JSON 序列化写出后端。 */
class CAORS_API field_writer final : public serialization::field_writer {
public:
  field_writer() noexcept;
  explicit field_writer(options options) noexcept;
  field_writer(options options, memory::memory_resource* scratch_resource) noexcept;
  explicit field_writer(containers::string& output);
  field_writer(containers::string& output, options options);
  field_writer(containers::string& output, options options,
               memory::memory_resource* scratch_resource);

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

  [[nodiscard]] const containers::string& text() const noexcept { return *text_; }
  void reset();

private:
  enum class context_kind {
    object,
    array,
  };

  struct context {
    context_kind kind = context_kind::object;
    bool first = true;
  };

  [[nodiscard]] error prepare_value();
  void mark_value_written() noexcept;
  [[nodiscard]] containers::string& output() noexcept { return *text_; }
  [[nodiscard]] error write_char(char value);
  [[nodiscard]] error write_text(std::string_view value);
  [[nodiscard]] error write_json_string(std::string_view value);
  [[nodiscard]] error write_newline_and_indent(std::size_t depth);

  options options_{};
  containers::string owned_text_{};
  containers::string* text_ = nullptr;
  caors::containers::vector<context> contexts_;
  bool expecting_value_ = false;
  bool root_written_ = false;
};

} // namespace caors::serialization::json
