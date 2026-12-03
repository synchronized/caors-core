// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_TYPE_SCHEMA_H_
#define CAORS_SERIALIZATION_TYPE_SCHEMA_H_

#include "caors/core/containers.h"
#include "caors/meta/type.h"
#include "caors/serialization/field_schema.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string_view>
#include <utility>

namespace caors::serialization {

namespace detail {

struct type_runtime_schema;
struct type_schema_access;

} // namespace detail

/**
 * @brief 序列化类型元信息。
 *
 * 字段配置按字段名引用 meta 属性。注册提交时会把显式字段解析为 `meta::property`；未显式指定字段时，
 * 会按当前注册类型的属性列表生成默认字段。
 */
struct type_schema {
  vector<field_schema> fields{};
  bool has_explicit_fields = false;

  [[nodiscard]] bool valid() const noexcept {
    for (const field_schema& field : fields) {
      if (!field.valid()) {
        return false;
      }
    }

    return true;
  }

private:
  friend struct detail::type_schema_access;

  std::shared_ptr<const detail::type_runtime_schema> runtime_{};
};

/** @brief 借用序列化字段描述。通过 find_schema 取得的视图在注册层分离后失效。 */
class schema_view {
public:
  using data_type = type_schema;

  schema_view() noexcept = default;
  explicit schema_view(const type_schema* schema) noexcept : schema_(schema) {}
  schema_view(meta::type owner, const type_schema* schema) noexcept
      : owner_(std::move(owner)), schema_(schema), owner_bound_(true) {}

  [[nodiscard]] bool valid() const noexcept {
    return schema_ != nullptr && (!owner_bound_ || owner_) && schema_->valid();
  }

  [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

  [[nodiscard]] const type_schema* get() const noexcept { return valid() ? schema_ : nullptr; }
  [[nodiscard]] const type_schema* raw() const noexcept { return get(); }
  [[nodiscard]] std::size_t field_count() const noexcept {
    return valid() ? schema_->fields.size() : 0;
  }
  [[nodiscard]] const field_schema* field_at(std::size_t index) const noexcept {
    return valid() && index < schema_->fields.size() ? &schema_->fields[index] : nullptr;
  }
  [[nodiscard]] bool has_explicit_fields() const noexcept {
    return valid() && schema_->has_explicit_fields;
  }

private:
  meta::type owner_{};
  const type_schema* schema_ = nullptr;
  bool owner_bound_ = false;
};

/** @brief 创建类型序列化配置。 */
[[nodiscard]] inline type_schema make_type_schema(std::initializer_list<field_options> fields) {
  type_schema schema{};
  schema.fields.reserve(fields.size());
  for (const field_options& field : fields) {
    schema.fields.emplace_back(field);
  }
  schema.has_explicit_fields = !schema.fields.empty();
  return schema;
}

/** @brief 借用当前类型的序列化字段描述，未登记时返回空视图。 */
[[nodiscard]] CAORS_API schema_view find_schema(meta::type type) noexcept;

} // namespace caors::serialization

#endif
