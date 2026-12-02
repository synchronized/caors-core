// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/plan_set_data.h"

#include "caors/serialization/error.h"

#include <algorithm>

namespace caors::serialization {
namespace {
using detail::plan_node;
using detail::plan_set_data;

// 冻结计划已验证透明表示链终止。导出只沿数据边读取，不调用原生转换。
std::size_t represented_node(const plan_set_data& plans, std::size_t index) {
  while (plans.nodes[index].representation)
    index = plans.nodes[index].element_node;
  return index;
}

bool is_named_record(const plan_node& node) { return node.guid && !node.variant; }

struct pending_record {
  std::size_t node;
  std::size_t parent;
  std::string_view field;
};

// 路径只在失败时构造。父索引指向首次发现该记录的字段，递归类型不会形成父索引环。
unexpected<plan_error> export_error(error cause, const base::vector<pending_record>& pending,
                                    std::size_t owner, std::string_view field = {}) {
  plan_error issue{cause};
  if (!field.empty())
    issue.path.emplace_back(field);
  while (owner != 0) {
    issue.path.emplace_back(pending[owner].field);
    owner = pending[owner].parent;
  }
  std::ranges::reverse(issue.path);
  return unexpected{std::move(issue)};
}
} // namespace

result<base::vector<record_schema>, plan_error> plan::export_record_schemas() const {
  const auto root = represented_node(*data_, index_);
  if (!is_named_record(data_->nodes[root]))
    return unexpected{plan_error{errc::unsupported}};
  base::vector<pending_record> pending{{root, 0, {}}};
  base::set<std::size_t> seen{root};
  base::vector<record_schema> schemas;
  for (std::size_t i = 0; i < pending.size(); ++i) {
    const auto& node = data_->nodes[pending[i].node];
    if (!node.record_version)
      return export_error(errc::invalid_argument, pending, i);
    record_schema schema{node.guid, node.record_version, {}};
    schema.fields.reserve(node.fields.size());
    for (const auto& field : node.fields) {
      auto child = represented_node(*data_, field.child);
      const auto& selected = data_->nodes[child];
      if (selected.sequence) {
        if (selected.sequence_identity ||
            selected.sequence->data.fixed_extent != meta::cap::dynamic_sequence_size)
          return export_error(errc::unsupported, pending, i, field.name);
        child = represented_node(*data_, selected.element_node);
      }
      const auto& leaf = data_->nodes[child];
      sequence_element_schema shape{};
      if (is_named_record(leaf)) {
        shape = {core::value_kind::record, leaf.guid};
        if (seen.insert(child).second)
          pending.push_back({child, i, field.name});
      } else if (leaf.is_scalar()) {
        shape.kind = leaf.scalar_kind;
      } else if (leaf.reference) {
        shape.kind = core::value_kind::guid;
      } else {
        return export_error(errc::unsupported, pending, i, field.name);
      }
      if (selected.sequence)
        schema.fields.push_back(
            {field.name, core::value_kind::sequence, field.required, {}, shape});
      else
        schema.fields.push_back({field.name, shape.kind, field.required, shape.record_type});
    }
    schemas.push_back(std::move(schema));
  }
  return schemas;
}
} // namespace caors::serialization
