// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/path.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/error.h"

#include <functional>
#include <memory>

namespace caors::serialization {

/** @brief 对同一记录的直接字段改名，两端均使用稳定逻辑名。 */
struct rename_field {
  caors::string from;
  caors::string to;
};

/** @brief 路径在目标快照中的状态。removed 表示源路径已删除，unresolved 表示源契约无法解释该路径。
 */
enum class path_mapping_status { unchanged, remapped, removed, unresolved };

/** @brief 只有 unchanged 和 remapped 携带可用的目标路径，空路径代表根。 */
struct path_migration_result {
  path_mapping_status status;
  caors::value_path path;
};

/** @brief 一个具名记录从 from_version 到下一版的显式编辑。所有名称针对源快照同时解释。 */
struct record_revision {
  caors::guid type;
  std::uint32_t from_version;
  std::uint32_t to_version;
  caors::vector<rename_field> renames{};
  caors::vector<caors::string> removals{};
  /** @brief 对新增字段安装已验证的常量。 */
  caors::vector<caors::record_field> insertions{};
  /** @brief 自定义迁移接管整个旧记录，返回目标记录。回调及其捕获须能安全用于并发调用。 */
  std::function<result<caors::value>(const caors::value&)> transform{};
  /** @brief 自定义转换可显式映射记录内的路径；省略或对非空尾部返回空路径时报告 unresolved。 */
  std::function<path_migration_result(std::span<const caors::value_step>)> transform_path{};
};

/** @brief 数据或契约错误。type 为出错记录，数据错误的 path 从根开始，契约错误的 path 相对于该记录。
 */
struct migration_error {
  error cause;
  caors::guid type;
  caors::value_path path{};
};

/** @brief 单次值遍历的预算。根计为一个节点，深度从 1 开始，最高允许 256。 */
struct migration_limits {
  std::size_t max_nodes = 1024U * 1024U;
  std::size_t max_depth = 64;
};

namespace detail {
struct record_migration_data;
}

/** @brief 可共享的相邻版本迁移。逻辑契约独立于注册代，自定义回调的代码须存活至回调析构完成。 */
class record_migration final {
public:
  /** @brief 按调用方指定的中间快照编译前向链。每个相邻快照对应一个修订，契约随结果共享持有。 */
  [[nodiscard]] static CAORS_API result<record_migration, migration_error>
  build(std::span<const data_schema> snapshots, std::span<const record_revision> revisions);

  /** @brief 共享持有自定义回调的代码所有者，最后一份链销毁时先析构回调再释放所有者。
   * 调用方保留的 revisions 仍须在卸载前释放。多模块由宿主聚合为一个所有者。
   */
  [[nodiscard]] static CAORS_API result<record_migration, migration_error>
  build(std::span<const data_schema> snapshots, std::span<const record_revision> revisions,
        std::shared_ptr<const void> callback_owner);

  /** @brief 验证并迁移不可变根。缺失的非必需字段保持缺失，失败时原值可继续使用。 */
  [[nodiscard]] CAORS_API result<caors::value, migration_error>
  migrate(const caors::value& source, migration_limits limits = {}) const;

  /** @brief 按契约重映射字段并保留位置下标。实际下标范围在读取具体存档时检查。 */
  [[nodiscard]] CAORS_API path_migration_result
  migrate_path(std::span<const caors::value_step> path) const;

private:
  explicit record_migration(std::shared_ptr<const detail::record_migration_data> data)
      : data_(std::move(data)) {}
  std::shared_ptr<const detail::record_migration_data> data_;
};
} // namespace caors::serialization
