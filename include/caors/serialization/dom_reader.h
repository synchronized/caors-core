// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DOM_READER_H_
#define CAORS_SERIALIZATION_DOM_READER_H_

#include "caors/core/value/value.h"
#include "caors/serialization/detail/field_reader.h"

namespace caors::serialization {

/** @brief 借用不可变值的读入后端，根值和暂存资源须活过读取器。 */
class CAORS_API field_value_reader final : public field_reader {
public:
  explicit field_value_reader(const core::value& value,
                              memory::memory_resource* scratch_resource = nullptr) noexcept;

  field_value_reader(core::value&&, memory::memory_resource* = nullptr) = delete;

  [[nodiscard]] format_features features() const noexcept override;
  [[nodiscard]] error begin_object(std::size_t field_count_hint = 0) override;
  [[nodiscard]] result<std::string_view> field_name_at(std::size_t index) const override;
  [[nodiscard]] error begin_field(const field_schema& field) override;
  [[nodiscard]] error begin_array(std::size_t& size) override;
  [[nodiscard]] error begin_element(std::size_t index) override;
  [[nodiscard]] error begin_dictionary(std::size_t& size) override;
  [[nodiscard]] error begin_entry(std::size_t index) override;
  [[nodiscard]] error begin_key() override;
  [[nodiscard]] error end_key() override;
  [[nodiscard]] error begin_value() override;
  [[nodiscard]] error end_value() override;
  [[nodiscard]] error end_entry() override;
  [[nodiscard]] error end_dictionary() override;
  [[nodiscard]] error read_bool(bool& value) override;
  [[nodiscard]] error read_i64(std::int64_t& value) override;
  [[nodiscard]] error read_u64(std::uint64_t& value) override;
  [[nodiscard]] error read_f64(double& value) override;
  [[nodiscard]] error read_string(string& value) override;
  [[nodiscard]] bool is_null() const noexcept override;
  [[nodiscard]] bool
  is_polymorphic_envelope(const serialization::context& context) const noexcept override;
  [[nodiscard]] error read_polymorphic_type_guid(const serialization::context& context,
                                                 type_guid& value) override;
  [[nodiscard]] error begin_polymorphic_value(const serialization::context& context) override;
  [[nodiscard]] error end_polymorphic_value() override;
  [[nodiscard]] error end_element() override;
  [[nodiscard]] error end_array() override;
  [[nodiscard]] error end_field() override;
  [[nodiscard]] error end_object() override;

private:
  [[nodiscard]] const core::record_field* find_member(const field_schema& field) const;
  [[nodiscard]] const core::value* current_value() const noexcept;

  struct dictionary_context {
    const core::value* source = nullptr;
    const core::map_entry* entry = nullptr;
    const core::value* pair = nullptr;
    const core::value* current = nullptr;
  };

  const core::value* root_ = nullptr;
  vector<const core::value*> object_stack_;
  vector<const core::record_field*> current_members_;
  vector<const core::value*> array_stack_;
  vector<const core::value*> current_elements_;
  vector<dictionary_context> dictionary_stack_;
  vector<const core::value*> polymorphic_values_;
  // 最近进入的字段、元素、键、值或多态载荷决定当前读取位置。
  vector<const core::value*> selected_;
};

} // namespace caors::serialization

#endif
