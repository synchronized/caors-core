// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/data/value.h"

namespace caors {

/** @brief 在借用的临时资源上编辑记录，发布的值独立于资源。字段名按字节比较并由构建器拥有。 */
class CAORS_API record_builder {
public:
  explicit record_builder(caors::guid type = {}, caors::memory_resource* scratch = nullptr)
      : type_(type), fields_(caors::allocator<record_field>{scratch}) {}
  /** @brief 插入 UTF-8 字段名；编码非法或名称重复时保留原记录并返回错误。 */
  [[nodiscard]] result<void> insert(std::string_view name, value content);
  /** @brief 更新已有字段；非法 UTF-8 或缺失名称返回错误，原值保持不变。 */
  [[nodiscard]] result<void> set(std::string_view name, value content);
  [[nodiscard]] result<void> erase(std::string_view name);
  void reserve(std::size_t count) { fields_.reserve(count); }
  /** @brief 验证并发布记录，成功后清空字段。 */
  [[nodiscard]] result<value> build() &&;

private:
  caors::guid type_;
  caors::vector<record_field> fields_;
};

/** @brief 在临时资源上按顺序编辑序列，build 保留空序列的模式。 */
class CAORS_API sequence_builder {
public:
  explicit sequence_builder(sequence_mode mode, caors::memory_resource* scratch = nullptr)
      : mode_(mode), elements_(caors::allocator<sequence_element>{scratch}) {}
  /** @brief 在给定下标插入，允许在末尾追加。身份必须符合模式且唯一。 */
  [[nodiscard]] result<void> insert(std::size_t index, sequence_element element);
  [[nodiscard]] result<void> append(sequence_element element) {
    return insert(elements_.size(), std::move(element));
  }
  /** @brief 更新指定位置的值，保留身份。 */
  [[nodiscard]] result<void> set(std::size_t index, value content);
  [[nodiscard]] result<void> erase(std::size_t index);
  [[nodiscard]] result<value> build() &&;

private:
  sequence_mode mode_;
  caors::vector<sequence_element> elements_;
};

/** @brief 在临时资源上编辑严格键映射，插入、修改、移除均检查键类型。 */
class CAORS_API map_builder {
public:
  explicit map_builder(caors::memory_resource* scratch = nullptr)
      : entries_(caors::allocator<map_entry>{scratch}) {}
  [[nodiscard]] result<void> insert(value key, value content);
  [[nodiscard]] result<void> set(const value& key, value content);
  [[nodiscard]] result<void> erase(const value& key);
  [[nodiscard]] result<value> build() &&;

private:
  caors::vector<map_entry> entries_;
};

/** @brief 用临时资源编辑唯一键集合，发布结果不借用该资源。 */
class CAORS_API set_builder {
public:
  explicit set_builder(memory_resource* scratch = nullptr) : elements_(allocator<value>{scratch}) {}
  /** @brief 重复或非法的元素插入失败。 */
  [[nodiscard]] result<void> insert(value element);
  /** @brief 移除已存在的元素，按严格键类型查找。 */
  [[nodiscard]] result<void> erase(const value& element);
  /** @brief 发布规范排序的集合。 */
  [[nodiscard]] result<value> build() &&;

private:
  caors::vector<value> elements_;
};

/** @brief 在同一借用资源上创建记录、序列和映射编辑器。
 * 资源须活到各编辑器销毁。发布的值独立于工厂和临时资源。
 */
class value_builder {
public:
  explicit value_builder(memory_resource* scratch = nullptr) noexcept : scratch_(scratch) {}
  /** @brief 创建空记录编辑器，可指定持久类型身份。 */
  [[nodiscard]] record_builder record(guid type = {}) const {
    return record_builder{type, scratch_};
  }
  /** @brief 创建指定身份模式的空序列编辑器。 */
  [[nodiscard]] sequence_builder sequence(sequence_mode mode) const {
    return sequence_builder{mode, scratch_};
  }
  /** @brief 创建空集合编辑器。 */
  [[nodiscard]] set_builder set() const { return set_builder{scratch_}; }
  /** @brief 创建按严格键匹配的空映射编辑器。 */
  [[nodiscard]] map_builder map() const { return map_builder{scratch_}; }

private:
  memory_resource* scratch_;
};

} // namespace caors
