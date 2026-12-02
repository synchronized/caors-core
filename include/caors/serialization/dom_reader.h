// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DOM_READER_H_
#define CAORS_SERIALIZATION_DOM_READER_H_

#include "caors/serialization/reader.h"

namespace caors::serialization {

/** @brief 从序列化 DOM 中间对象读取数据的后端。 */
class CAORS_API variant_reader final : public reader {
public:
  explicit variant_reader(const variant& value,
                          memory::memory_resource* scratch_resource = nullptr) noexcept;

  [[nodiscard]] format_features features() const noexcept override;
  [[nodiscard]] error begin_object(const type_schema& type) override;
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
  [[nodiscard]] const variant* current_variant() const noexcept override;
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
  [[nodiscard]] const meta::variant_member* find_member(const field_schema& field) const;
  [[nodiscard]] const variant* current_value() const noexcept;

  struct dictionary_context {
    const variant* source = nullptr;
    const meta::variant_entry* entry = nullptr;
    const variant* pair = nullptr;
    const variant* current = nullptr;
  };

  const variant* root_ = nullptr;
  vector<const variant*> object_stack_;
  vector<const meta::variant_member*> current_members_;
  vector<const variant*> array_stack_;
  vector<const variant*> current_elements_;
  vector<dictionary_context> dictionary_stack_;
  vector<const variant*> polymorphic_values_;
  // 最近进入的字段、元素、键、值或多态载荷决定当前读取位置。
  vector<const variant*> selected_;
};

} // namespace caors::serialization

#endif
