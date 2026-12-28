// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/map.h"
#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/path.h"
#include "caors/data/value.h"
#include "caors/identity/stable_type_id.h"
#include "caors/serialization/value_format.h"

namespace caors::serialization {

/** @brief 字段引用同一快照中的节点。required 只控制字段是否可以缺失。 */
struct schema_field {
  caors::string name;
  std::size_t child;
  bool required = false;
  bool operator==(const schema_field&) const = default;
};
/** @brief 记录的持久化身份与局部版本。匿名记录的版本为零。 */
struct schema_record {
  caors::guid type{};
  std::uint32_t version{};
  caors::vector<schema_field> fields{};
  bool operator==(const schema_record&) const = default;
};
/** @brief 序列保留元素身份模式和定长约束，空 extent 表示动态长度。 */
struct schema_sequence {
  std::size_t element;
  caors::sequence_mode mode{};
  std::optional<std::size_t> extent{};
  bool operator==(const schema_sequence&) const = default;
};
/** @brief 集合元素引用合法键标量或枚举节点。 */
struct schema_set {
  std::size_t element;
  bool operator==(const schema_set&) const = default;
};
/** @brief 映射分别约束严格键和值。 */
struct schema_map {
  std::size_t key, mapped;
  bool operator==(const schema_map&) const = default;
};
/** @brief null 或内部值，内部节点本身须排除 null。 */
struct schema_optional {
  std::size_t element;
  bool operator==(const schema_optional&) const = default;
};
/** @brief 枚举保存名称，aliases 中每个别名指向其规范名称。 */
struct schema_enum {
  caors::vector<caors::string> names;
  caors::map<caors::string, caors::string, std::less<>> aliases{};
  bool operator==(const schema_enum&) const = default;
};
/** @brief tag 与对应载荷的契约节点。 */
struct schema_case {
  caors::value_tag tag;
  std::size_t child;
  bool operator==(const schema_case&) const = default;
};
/** @brief 同一分支集合使用全局 GUID 或同一域的局部标记。 */
struct schema_tagged {
  caors::vector<schema_case> cases;
  bool operator==(const schema_tagged&) const = default;
};
/** @brief 自定义 Codec 未提供结构契约。nullable 保留其声明的空值语义。 */
struct schema_opaque {
  bool nullable;
  bool operator==(const schema_opaque&) const = default;
};
/** @brief GUID 引用的稳定域和声明目标。二者都必须非空，目标无需在本图中定义。 */
struct schema_reference {
  /** @brief 引用在逻辑数据中的固定存储种类，不随域或目标类型变化。 */
  static constexpr caors::value_kind storage = caors::value_kind::guid;
  caors::stable_type_id domain;
  caors::stable_type_id target;
  bool operator==(const schema_reference&) const = default;
};

/** @brief 拥有型逻辑地址。映射键引用以最后的 key_step 标识键本身，其余路径指向值。 */
struct reference_location {
  caors::value_path path;
  bool map_key = false;
};

/** @brief 一次非空引用，独立拥有其声明和位置，不借用注册表或输入。 */
struct schema_reference_occurrence {
  caors::guid id;
  schema_reference declaration;
  reference_location location;
};

/** @brief 逻辑契约节点。value_kind 仅用于标量和二进制。 */
using schema_node =
    std::variant<caors::value_kind, schema_record, schema_sequence, schema_map, schema_optional,
                 schema_enum, schema_tagged, schema_opaque, schema_set, schema_reference>;

/** @brief 契约或数据诊断。node 为出错的快照节点，path 为从输入根开始的逻辑路径。 */
struct schema_error {
  error cause;
  std::size_t node{};
  caors::value_path path{};
};
/** @brief 含 opaque 载荷时只能报告已完成通用结构检查。 */
enum class validation_status { complete, contains_opaque };

/** @brief 独立拥有节点与名称的冻结契约图，节点下标仅在本快照中有效。 */
class data_schema final {
public:
  data_schema(const data_schema&) noexcept = default;
  data_schema& operator=(const data_schema&) noexcept = default;
  /** @brief 校验全部引用、类型身份及名称后冻结。允许经容器或记录形成递归边。 */
  [[nodiscard]] static CAORS_API result<data_schema, schema_error>
  build(std::span<const schema_node> nodes, std::size_t root = 0);
  [[nodiscard]] std::size_t root() const noexcept { return root_; }
  [[nodiscard]] std::span<const schema_node> nodes() const noexcept { return *nodes_; }
  /** @brief 借助同一份不可变存储把指定节点作为根。下标无效时返回 missing_type。 */
  [[nodiscard]] CAORS_API result<data_schema, schema_error> sub_schema(std::size_t index) const;
  /** @brief 离线检查必需字段、精确种类、身份与遍历预算。失败时保留出错路径。 */
  [[nodiscard]] CAORS_API result<validation_status, schema_error>
  validate(const caors::value& value, value_format_limits limits = {}) const;

  /** @brief 校验并按数据顺序收集非空引用。保留重复项，遇到不透明载荷或错误时不返回部分结果。 */
  [[nodiscard]] CAORS_API result<caors::vector<schema_reference_occurrence>, schema_error>
  scan_references(const caors::value& value, value_format_limits limits = {}) const;

private:
  data_schema(std::shared_ptr<const caors::vector<schema_node>> nodes, std::size_t root)
      : nodes_(std::move(nodes)), root_(root) {}
  std::shared_ptr<const caors::vector<schema_node>> nodes_;
  std::size_t root_;
};

/** @brief 用稳定名称和快照内的节点下标编码历史契约。结果可用任一自描述格式保存。 */
[[nodiscard]] CAORS_API result<caors::value> encode_schema(const data_schema& schema);
/** @brief 校验版本、节点及引用后恢复历史快照，无需原生注册代。 */
[[nodiscard]] CAORS_API result<data_schema, schema_error>
decode_schema(const caors::value& document);

} // namespace caors::serialization
