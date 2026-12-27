// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/data/patch.h"
#include "caors/serialization/yaml.h"

namespace caors::serialization::yaml {
/** @brief 身份序列项的包装、身份字段和内容字段共享同一条逻辑路径。 */
enum class annotation_target { node, identity, payload };

/** @brief 注释文本包含井号，不包含换行。空路径对应文档本身。 */
struct annotation {
  value_path path;
  caors::vector<caors::string> before;
  caors::string side;
  caors::vector<caors::string> trailing;
  annotation_target target = annotation_target::node;
};

/** @brief 拥有逻辑根和注释的快照。使用逻辑路径关联字段、序列项、映射值和集合元素。 */
class document {
public:
  /** @brief 引用仅在当前快照有效且未被赋值期间有效。 */
  [[nodiscard]] const caors::value& root() const noexcept { return root_; }
  /** @brief 借用当前快照的注释，生命周期与 root() 相同。 */
  [[nodiscard]] std::span<const annotation> annotations() const noexcept { return notes_; }
  /** @brief 顺序应用补丁，失败不改变旧快照。保存时再按契约校验结果。 */
  [[nodiscard]] CAORS_API result<document, value_patch_error>
  apply(std::span<const patch_operation> patch) const;

private:
  document(caors::value root, caors::vector<annotation> notes)
      : root_(std::move(root)), notes_(std::move(notes)) {}
  friend CAORS_API result<document, value_format_error>
  decode_document(const data_schema&, std::string_view, value_format_limits);
  caors::value root_;
  caors::vector<annotation> notes_;
};
/** @brief 读取普通 YAML 文档。无法关联到逻辑路径的注释返回错误。 */
[[nodiscard]] CAORS_API result<document, value_format_error>
decode_document(const data_schema& schema, std::string_view text, value_format_limits limits = {});
/** @brief 校验逻辑根并按块式写回注释。 */
[[nodiscard]] CAORS_API result<caors::string, schema_error>
encode(const data_schema& schema, const document& doc, value_format_limits limits = {});
} // namespace caors::serialization::yaml
