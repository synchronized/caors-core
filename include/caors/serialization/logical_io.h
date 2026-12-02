// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/value/value.h"

#include <algorithm>
#include <optional>

namespace caors::serialization::logical {

/** @brief 逻辑值的只读节点。节点及返回的文本、字节和子节点都借用输入，只在读取期间有效。 */
class reader_node {
public:
  explicit reader_node(const core::value& v) noexcept : value_(&v) {}
  reader_node(core::value&&) = delete;
  /** @brief 借用当前适配器指向的不可变逻辑值。 */
  [[nodiscard]] const core::value& value() const noexcept { return *value_; }
  [[nodiscard]] core::value_kind kind() const noexcept { return value_->kind(); }
  /** @brief 精确读取标量，类型不匹配时返回空指针。 */
  template <typename T> [[nodiscard]] const T* get_if() const noexcept {
    return value_->get_if<T>();
  }
  [[nodiscard]] std::optional<std::string_view> string() const noexcept {
    if (auto* s = value_->as_string())
      return std::string_view{*s};
    return {};
  }
  [[nodiscard]] std::optional<std::span<const std::byte>> binary() const noexcept {
    if (auto* b = value_->get_if<core::shared_byte_buffer>())
      return b->view();
    return {};
  }
  /** @brief 按逻辑名称查记录字段，缺失与值为 null 可区分。 */
  [[nodiscard]] std::optional<reader_node> find(std::string_view name) const noexcept {
    const auto* r = value_->as_record();
    if (!r)
      return {};
    auto it = std::ranges::lower_bound(r->fields, name, {}, &core::record_field::name);
    if (it == r->fields.end() || it->name != name)
      return {};
    return reader_node{it->content};
  }
  /** @brief 返回记录、序列或映射的项数，其他种类返回空。 */
  [[nodiscard]] std::optional<std::size_t> size() const noexcept {
    if (auto* r = value_->as_record())
      return r->fields.size();
    if (auto* s = value_->as_sequence())
      return s->elements.size();
    if (auto* m = value_->as_map())
      return m->entries.size();
    return {};
  }
  /** @brief 记录的类型 GUID；无类型记录返回 nil，非记录返回空。 */
  [[nodiscard]] std::optional<base::guid> record_type() const noexcept {
    if (auto* r = value_->as_record())
      return r->type;
    return {};
  }
  /** @brief 借用指定下标记录字段的名称。 */
  [[nodiscard]] std::optional<std::string_view> field_name(std::size_t i) const noexcept {
    if (auto* r = value_->as_record(); r && i < r->fields.size())
      return r->fields[i].name;
    return {};
  }
  /** @brief 读取序列模式及元素身份；位置序列的元素身份为 nil。 */
  [[nodiscard]] std::optional<core::sequence_mode> sequence_mode() const noexcept {
    if (auto* s = value_->as_sequence())
      return s->mode;
    return {};
  }
  [[nodiscard]] std::optional<base::guid> identity_at(std::size_t i) const noexcept {
    if (auto* s = value_->as_sequence(); s && i < s->elements.size())
      return s->elements[i].identity;
    return {};
  }
  /** @brief 访问记录字段、序列元素或映射条目的值。错误种类或越界返回空。 */
  [[nodiscard]] std::optional<reader_node> at(std::size_t i) const noexcept {
    if (auto* r = value_->as_record(); r && i < r->fields.size())
      return reader_node{r->fields[i].content};
    if (auto* s = value_->as_sequence(); s && i < s->elements.size())
      return reader_node{s->elements[i].content};
    if (auto* m = value_->as_map(); m && i < m->entries.size())
      return reader_node{m->entries[i].content};
    return {};
  }
  /** @brief 借用映射条目的逻辑键。 */
  [[nodiscard]] std::optional<reader_node> key_at(std::size_t i) const noexcept {
    if (auto* m = value_->as_map(); m && i < m->entries.size())
      return reader_node{m->entries[i].key};
    return {};
  }
  /** @brief 读取分支标签与被包装的内容。 */
  [[nodiscard]] std::optional<core::value_tag> tag() const noexcept {
    if (auto* t = value_->as_tagged())
      return t->tag;
    return {};
  }
  [[nodiscard]] std::optional<reader_node> content() const noexcept {
    if (auto* t = value_->as_tagged())
      return reader_node{t->content};
    return {};
  }

private:
  const core::value* value_;
};

/** @brief 格式无关的逻辑写出事件。一次调用写一个根，容器须声明准确数量。
 * field、key、element_identity 后跟对应的值；位置序列直接写元素。写入失败后丢弃本次输出。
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
  [[nodiscard]] virtual error write_guid(base::guid) = 0;
  [[nodiscard]] virtual error write_string(std::string_view) = 0;
  [[nodiscard]] virtual error write_binary(std::span<const std::byte>) = 0;
  [[nodiscard]] virtual error begin_record(base::guid type, std::size_t count) = 0;
  [[nodiscard]] virtual error field(std::string_view name) = 0;
  [[nodiscard]] virtual error end_record() = 0;
  [[nodiscard]] virtual error begin_sequence(core::sequence_mode mode, std::size_t count) = 0;
  [[nodiscard]] virtual error element_identity(base::guid id) = 0;
  [[nodiscard]] virtual error end_sequence() = 0;
  [[nodiscard]] virtual error begin_map(std::size_t count) = 0;
  [[nodiscard]] virtual error key(const core::value& key) = 0;
  [[nodiscard]] virtual error end_map() = 0;
  [[nodiscard]] virtual error begin_tagged(core::value_tag tag) = 0;
  [[nodiscard]] virtual error end_tagged() = 0;
};

} // namespace caors::serialization::logical
