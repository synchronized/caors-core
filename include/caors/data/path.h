// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/data/value.h"

namespace caors {
/** @brief 按拥有的字段名称定位记录成员。 */
struct property_step {
  caors::string name;
};
/** @brief 按下标定位位置序列。 */
struct index_step {
  std::size_t index;
};
/** @brief 按稳定 GUID 定位身份序列。 */
struct identity_step {
  caors::guid identity;
};
/** @brief 按严格键定位映射值或集合元素。集合元素只允许读取，修改须移除后插入。 */
struct key_step {
  value key;
};
/** @brief 匹配完整标记后进入分支内容。 */
struct tagged_step {
  value_tag tag;
};
using value_step = std::variant<property_step, index_step, identity_step, key_step, tagged_step>;
using value_path = caors::vector<value_step>;

/** @brief 路径错误的步序从零开始。 */
enum class path_errc { wrong_kind, missing, invalid_key, tag_mismatch, duplicate, value_mismatch };
struct value_path_error {
  std::size_t step;
  path_errc reason;
};

/** @brief 编码逻辑路径为自描述值，持有字段名及严格类型的键，不保存原生地址。
 * 无效 UTF-8、nil 身份、非法键或标记返回 invalid_key 和步序。
 */
[[nodiscard]] CAORS_API result<value, value_path_error>
encode_value_path(std::span<const value_step> path);
/** @brief 严格解码 v1 路径。拒绝未知版本、未知步骤及超出本机下标范围的值。
 * 结果独立于输入文档，根结构错误的步序为零。调用方应在读取文档时限制集合大小。
 */
[[nodiscard]] CAORS_API result<value_path, value_path_error>
decode_value_path(const value& document);

/** @brief 读取并持有路径所指的值，空路径返回根。 */
[[nodiscard]] CAORS_API result<value, value_path_error> read_path(const value& root,
                                                            std::span<const value_step> path);
/** @brief 用新值替换已存在的节点并返回新根。只重建祖先，失败时原树可继续使用。 */
[[nodiscard]] CAORS_API result<value, value_path_error>
replace_path(const value& root, std::span<const value_step> path, value replacement);
} // namespace caors
