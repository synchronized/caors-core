// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/path.h"

namespace caors {

/** @brief 替换路径处的完整值，空路径表示根。 */
struct replace_value {
  value content;
};
/** @brief 在记录中插入新名称，或按精确名称移除已有字段。 */
struct record_insert {
  record_field field;
};
struct record_remove {
  containers::string name;
};
/** @brief 序列插入位置属于当前序列，允许等于长度。元素身份必须符合序列模式。 */
struct sequence_insert {
  std::size_t index;
  sequence_element element;
};
/** @brief 位置序列使用下标，身份序列使用 GUID。 */
using sequence_selector = std::variant<index_step, identity_step>;
struct sequence_remove {
  sequence_selector source;
};
/** @brief 移动到元素在最终序列中的下标。目的下标必须小于原长度。 */
struct sequence_move {
  sequence_selector source;
  std::size_t destination;
};
/** @brief 插入新键或移除已有键。键种类参与匹配。 */
struct map_insert {
  map_entry entry;
};
struct map_remove {
  value key;
};

/** @brief 校验当前步骤所见的逻辑值；失配拒绝整批补丁，成功时不产生逆操作。 */
struct test_value {
  value expected;
};

using patch_action = std::variant<replace_value, record_insert, record_remove, sequence_insert,
                                  sequence_remove, sequence_move, map_insert, map_remove, test_value>;
/** @brief 替换与校验的路径指向目标值，其余操作的路径指向容器。 */
struct patch_operation {
  value_path path;
  patch_action action;
};
using value_patch = containers::vector<patch_operation>;

/** @brief operation 为失败操作下标；若为操作数错误，step 等于路径长度。 */
struct value_patch_error {
  std::size_t operation;
  value_path_error location;
};
/** @brief inverse 按执行顺序保存，用于恢复本次 output 对应的输入。 */
struct patch_result {
  value output;
  value_patch inverse;
};

/** @brief 顺序应用所有操作并返回新的不可变根。失败时原根仍可使用。 */
[[nodiscard]] CAORS_API result<value, value_patch_error>
apply_patch(const value& root, std::span<const patch_operation> patch);
/** @brief 成功时同时交付新根与逆补丁，失败时不交付部分结果。 */
[[nodiscard]] CAORS_API result<patch_result, value_patch_error>
apply_patch_with_inverse(const value& root, std::span<const patch_operation> patch);

/** @brief 差异计算的结构工作额度。每次比较值、扫描容器项、移动身份槽位或复制路径步消耗一个单位。
 * 不计文本、二进制的字节比较以及分配器耗时。 */
struct diff_limits {
  std::size_t max_work;
};

/** @brief 结构工作额度耗尽，未交付部分补丁。 */
enum class diff_errc { work_limit };

/** @brief 在指定工作额度内生成补丁。超限时由调用方决定是否改用快照。 */
[[nodiscard]] CAORS_API result<value_patch, diff_errc> diff(const value& before, const value& after,
                                                            diff_limits limits);

/** @brief 生成从 before 到 after 的确定性补丁。相同输入返回空补丁。 */
[[nodiscard]] CAORS_API value_patch diff(const value& before, const value& after);

} // namespace caors
