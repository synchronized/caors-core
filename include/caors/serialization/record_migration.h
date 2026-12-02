// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/value/path.h"
#include "caors/serialization/error.h"

#include <optional>

namespace caors::serialization {

/** @brief 位置序列的元素契约。元素可为标量、二进制或通过 GUID 引用的具名记录。 */
struct sequence_element_schema {
  core::value_kind kind;
  base::guid record_type{};
  bool operator==(const sequence_element_schema&) const = default;
};

/** @brief 离线字段契约。record 用 record_type 引用具名记录，sequence 用 element 描述位置序列元素。
 */
struct record_field_schema {
  base::string name;
  core::value_kind kind;
  bool required = false;
  base::guid record_type{};
  std::optional<sequence_element_schema> element{};
};

/** @brief 一份具名记录的局部版本。字段的存在要求与值的种类分别描述。 */
struct record_schema {
  base::guid type;
  std::uint32_t version;
  base::vector<record_field_schema> fields;
};

/** @brief 对同一记录的直接字段改名，两端均使用稳定逻辑名。 */
struct rename_field {
  base::string from;
  base::string to;
};

/** @brief 一个具名记录从 from_version 到下一版的显式编辑。所有名称针对源快照同时解释。 */
struct record_revision {
  base::guid type;
  std::uint32_t from_version;
  std::uint32_t to_version;
  base::vector<rename_field> renames{};
  base::vector<base::string> removals{};
};

/** @brief 路径在目标快照中的状态。removed 表示源路径已删除，unresolved 表示源契约无法解释该路径。
 */
enum class path_mapping_status { unchanged, remapped, removed, unresolved };

/** @brief 只有 unchanged 和 remapped 携带可用的目标路径，空路径代表根。 */
struct path_migration_result {
  path_mapping_status status;
  core::value_path path;
};

/** @brief 数据或契约错误。type 为出错记录，数据错误的 path 从根开始，契约错误的 path 相对于该记录。
 */
struct migration_error {
  error cause;
  base::guid type;
  core::value_path path{};
};

/** @brief 单次值遍历的预算。根计为一个节点，深度从 1 开始，最高允许 256。 */
struct migration_limits {
  std::size_t max_nodes = 1024U * 1024U;
  std::size_t max_depth = 64;
};

namespace detail {
struct record_migration_data;
}

/** @brief 可共享的相邻版本迁移。拥有执行所需的逻辑契约，与注册代和原生代码寿命无关。 */
class record_migration final {
public:
  /** @brief 从两份显式记录图编译一步修订。快照内 GUID
   * 唯一，可引用自身。未修订的同版本记录必须契约相同。 */
  [[nodiscard]] static CAORS_API result<record_migration, migration_error>
  build(base::guid root, std::span<const record_schema> source,
        std::span<const record_schema> target, const record_revision& revision);

  /** @brief 验证并迁移不可变根。缺失的非必需字段保持缺失，失败时原值可继续使用。 */
  [[nodiscard]] CAORS_API result<core::value, migration_error>
  migrate(const core::value& source, migration_limits limits = {}) const;

  /** @brief 按契约重映射字段并保留位置下标。实际下标范围在读取具体存档时检查。 */
  [[nodiscard]] CAORS_API path_migration_result
  migrate_path(std::span<const core::value_step> path) const;

private:
  explicit record_migration(std::shared_ptr<const detail::record_migration_data> data)
      : data_(std::move(data)) {}
  std::shared_ptr<const detail::record_migration_data> data_;
};
} // namespace caors::serialization
