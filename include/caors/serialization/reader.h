// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/value.h"

#include <algorithm>
#include <optional>

namespace caors::serialization {

namespace detail {
struct indexed_container;
}

/** @brief 逻辑值的只读节点。节点及返回的文本、字节和子节点都借用输入，只在读取期间有效。 */
class reader_node {
public:
  explicit reader_node(const caors::value& v) noexcept : value_(&v) {}
  reader_node(caors::value&&) = delete;
  explicit reader_node(const detail::indexed_container& container) noexcept : index_(&container) {}
  reader_node(detail::indexed_container&&) = delete;
  [[nodiscard]] caors::value_kind kind() const noexcept;
  /** @brief 为离线契约校验收集独立的值，已有不可变值共享其拥有数据。 */
  [[nodiscard]] CAORS_API result<caors::value> materialize() const;
  /** @brief 精确读取标量，类型不匹配时返回空指针。 */
  template <typename T> [[nodiscard]] const T* get_if() const noexcept {
    return value_ ? value_->get_if<T>() : nullptr;
  }
  [[nodiscard]] std::optional<std::string_view> string() const noexcept {
    if (auto* s = value_ ? value_->as_string() : nullptr)
      return std::string_view{*s};
    return {};
  }
  [[nodiscard]] std::optional<std::span<const std::byte>> binary() const noexcept {
    if (auto* b = get_if<caors::shared_byte_buffer>())
      return b->view();
    return {};
  }
  /** @brief 按逻辑名称查记录字段，缺失与值为 null 可区分。 */
  [[nodiscard]] std::optional<reader_node> find(std::string_view name) const noexcept;
  /** @brief 返回记录、序列、集合或映射的项数，其他种类返回空。 */
  [[nodiscard]] std::optional<std::size_t> size() const noexcept;
  /** @brief 记录的类型 GUID；无类型记录返回 nil，非记录返回空。 */
  [[nodiscard]] std::optional<caors::guid> record_type() const noexcept;
  /** @brief 借用指定下标记录字段的名称。 */
  [[nodiscard]] std::optional<std::string_view> field_name(std::size_t i) const noexcept;
  /** @brief 读取序列模式及元素身份；位置序列的元素身份为 nil。 */
  [[nodiscard]] std::optional<caors::sequence_mode> sequence_mode() const noexcept;
  [[nodiscard]] std::optional<caors::guid> identity_at(std::size_t i) const noexcept;
  /** @brief 访问记录字段、序列元素、集合元素或映射条目的值。错误种类或越界返回空。 */
  [[nodiscard]] std::optional<reader_node> at(std::size_t i) const noexcept;
  /** @brief 借用映射条目的逻辑键。 */
  [[nodiscard]] std::optional<reader_node> key_at(std::size_t i) const noexcept;
  /** @brief 读取分支标签与被包装的内容。 */
  [[nodiscard]] std::optional<caors::value_tag> tag() const noexcept;
  [[nodiscard]] std::optional<reader_node> content() const noexcept;

private:
  const caors::value* value_ = nullptr;
  const detail::indexed_container* index_ = nullptr;
};

namespace detail {
struct indexed_child {
  caors::string name;
  reader_node node;
};
struct indexed_container {
  caors::value_kind kind;
  caors::guid type;
  caors::vector<indexed_child> children;
};
} // namespace detail

inline caors::value_kind reader_node::kind() const noexcept {
  return index_ ? index_->kind : value_->kind();
}
inline std::optional<reader_node> reader_node::find(std::string_view name) const noexcept {
  if (index_) {
    if (index_->kind != caors::value_kind::record)
      return {};
    const auto it =
        std::ranges::lower_bound(index_->children, name, {}, &detail::indexed_child::name);
    if (it != index_->children.end() && it->name == name)
      return it->node;
    return {};
  }
  const auto* field = value_->find_field(name);
  if (!field)
    return {};
  return reader_node{field->content};
}
inline std::optional<std::size_t> reader_node::size() const noexcept {
  if (index_) {
    return index_->children.size();
  }
  if (auto* r = value_->as_record())
    return r->fields.size();
  if (auto* s = value_->as_sequence())
    return s->elements.size();
  if (auto* set = value_->as_set())
    return set->elements.size();
  if (auto* m = value_->as_map())
    return m->entries.size();
  return {};
}
inline std::optional<caors::guid> reader_node::record_type() const noexcept {
  if (index_) {
    return index_->kind == caors::value_kind::record ? std::optional{index_->type} : std::nullopt;
  }
  if (auto* r = value_->as_record())
    return r->type;
  return {};
}
inline std::optional<std::string_view> reader_node::field_name(std::size_t i) const noexcept {
  if (index_) {
    return index_->kind == caors::value_kind::record && i < index_->children.size()
               ? std::optional{std::string_view{index_->children[i].name}}
               : std::nullopt;
  }
  if (auto* r = value_->as_record(); r && i < r->fields.size())
    return r->fields[i].name;
  return {};
}
inline std::optional<caors::sequence_mode> reader_node::sequence_mode() const noexcept {
  if (index_) {
    return index_->kind == caors::value_kind::sequence
               ? std::optional{caors::sequence_mode::positional}
               : std::nullopt;
  }
  if (auto* s = value_->as_sequence())
    return s->mode;
  return {};
}
inline std::optional<caors::guid> reader_node::identity_at(std::size_t i) const noexcept {
  if (index_) {
    return index_->kind == caors::value_kind::sequence && i < index_->children.size()
               ? std::optional{caors::guid{}}
               : std::nullopt;
  }
  if (auto* s = value_->as_sequence(); s && i < s->elements.size())
    return s->elements[i].identity;
  return {};
}
inline std::optional<reader_node> reader_node::at(std::size_t i) const noexcept {
  if (index_) {
    return i < index_->children.size() ? std::optional{index_->children[i].node} : std::nullopt;
  }
  if (auto* r = value_->as_record(); r && i < r->fields.size())
    return reader_node{r->fields[i].content};
  if (auto* s = value_->as_sequence(); s && i < s->elements.size())
    return reader_node{s->elements[i].content};
  if (auto* set = value_->as_set(); set && i < set->elements.size())
    return reader_node{set->elements[i]};
  if (auto* m = value_->as_map(); m && i < m->entries.size())
    return reader_node{m->entries[i].content};
  return {};
}
inline std::optional<reader_node> reader_node::key_at(std::size_t i) const noexcept {
  if (index_) {
    return {};
  }
  if (auto* m = value_->as_map(); m && i < m->entries.size())
    return reader_node{m->entries[i].key};
  return {};
}
inline std::optional<caors::value_tag> reader_node::tag() const noexcept {
  if (index_) {
    return {};
  }
  if (auto* t = value_->as_tagged())
    return t->tag;
  return {};
}
inline std::optional<reader_node> reader_node::content() const noexcept {
  if (index_) {
    return {};
  }
  if (auto* t = value_->as_tagged())
    return reader_node{t->content};
  return {};
}

/** @brief 根节点及其子节点只在后端和输入存活期间有效。 */
class reader {
public:
  virtual ~reader() = default;
  [[nodiscard]] virtual reader_node root() const noexcept = 0;
};

/** @brief 借用不可变值，读取期间由调用方保持值存活。 */
class value_reader final : public reader {
public:
  explicit value_reader(const caors::value& value) noexcept : root_(value) {}
  value_reader(caors::value&&) = delete;
  [[nodiscard]] reader_node root() const noexcept override { return root_; }

private:
  reader_node root_;
};

} // namespace caors::serialization
