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

template <typename F> void remap_children(schema_node& shape, F map) {
  if (auto* r = std::get_if<schema_record>(&shape))
    for (auto& f : r->fields)
      f.child = map(f.child);
  else if (auto* s = std::get_if<schema_sequence>(&shape))
    s->element = map(s->element);
  else if (auto* m = std::get_if<schema_map>(&shape)) {
    m->key = map(m->key);
    m->mapped = map(m->mapped);
  } else if (auto* o = std::get_if<schema_optional>(&shape))
    o->element = map(o->element);
  else if (auto* t = std::get_if<schema_tagged>(&shape))
    for (auto& c : t->cases)
      c.child = map(c.child);
}

// 只将 Codec 根可达的节点接入计划。根本身使用已为原生类型预留的下标。
void import_codec(const data_schema& schema, std::size_t root, base::vector<schema_node>& output) {
  base::map<std::size_t, std::size_t> indices{{schema.root(), root}};
  base::vector<std::size_t> pending{schema.root()};
  for (std::size_t i = 0; i < pending.size(); ++i) {
    auto source = pending[i];
    auto shape = schema.nodes()[source];
    remap_children(shape, [&](std::size_t child) {
      auto [it, added] = indices.emplace(child, output.size());
      if (added) {
        output.emplace_back();
        pending.push_back(child);
      }
      return it->second;
    });
    output[indices.at(source)] = std::move(shape);
  }
}

bool equivalent(const base::vector<schema_node>& nodes, std::size_t left, std::size_t right) {
  using pair = std::pair<std::size_t, std::size_t>;
  base::set<pair> seen;
  base::vector<pair> pending{{left, right}};
  while (!pending.empty()) {
    const auto [a, b] = pending.back();
    pending.pop_back();
    if (a == b || !seen.emplace(a, b).second)
      continue;
    auto lhs = nodes[a], rhs = nodes[b];
    base::vector<std::size_t> children;
    remap_children(lhs, [&](std::size_t i) {
      children.push_back(i);
      return children.size() - 1;
    });
    std::size_t pos = 0;
    remap_children(rhs, [&](std::size_t i) {
      if (pos < children.size())
        pending.emplace_back(children[pos], i);
      return pos++;
    });
    if (lhs != rhs)
      return false;
  }
  return true;
}

result<data_schema, schema_error> freeze_format(base::vector<schema_node>& nodes,
                                                std::size_t root) {
  base::map<base::guid, std::size_t> named;
  base::map<std::size_t, std::size_t> aliases;
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (auto* r = std::get_if<schema_record>(&nodes[i]); r && r->type) {
      auto [it, added] = named.emplace(r->type, i);
      if (!added) {
        if (!equivalent(nodes, it->second, i))
          return unexpected{schema_error{errc::invalid_type, i}};
        aliases.emplace(i, it->second);
      }
    }
  }
  if (aliases.empty())
    return data_schema::build(nodes, root);
  base::vector<std::size_t> indices(nodes.size());
  base::vector<schema_node> unique;
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (auto it = aliases.find(i); it != aliases.end()) {
      indices[i] = indices[it->second];
      continue;
    }
    indices[i] = unique.size();
    unique.push_back(std::move(nodes[i]));
  }
  for (auto& n : unique)
    remap_children(n, [&](std::size_t i) { return indices[i]; });
  return data_schema::build(unique, indices[root]);
}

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

result<detail::format_plan, schema_error> detail::compile_format(const plan_set_data& data,
                                                                 std::size_t index) {
  bool direct_io = true;
  base::map<std::size_t, std::size_t> indices;
  base::vector<std::pair<std::size_t, std::size_t>> pending;
  base::vector<schema_node> nodes;
  auto link = [&](std::size_t raw) {
    const auto native = represented_node(data, raw);
    auto [it, added] = indices.emplace(native, nodes.size());
    if (added) {
      nodes.emplace_back();
      pending.emplace_back(native, it->second);
    }
    return it->second;
  };
  const auto root = link(index);
  for (std::size_t i = 0; i < pending.size(); ++i) {
    const auto [source, target] = pending[i];
    const auto& n = data.nodes[source];
    direct_io = direct_io && n.supports_config();
    schema_node shape;
    if (n.codec && n.codec->data.schema) {
      import_codec(*n.codec->data.schema, target, nodes);
      continue;
    }
    if (n.codec)
      shape = schema_opaque{n.codec->data.nullable};
    else if (n.owner) {
      schema_tagged branches;
      for (const auto& c : n.candidates)
        branches.cases.push_back({core::global_tag{c.tag}, link(c.child)});
      shape = schema_optional{nodes.size()};
      nodes.emplace_back(std::move(branches));
    } else if (n.variant) {
      schema_tagged branches;
      for (const auto& c : n.alternatives)
        branches.cases.push_back({core::scoped_tag{n.guid, c.id}, link(c.child)});
      shape = std::move(branches);
    } else if (n.optional)
      shape = schema_optional{link(n.element_node)};
    else if (n.reference)
      shape = core::value_kind::guid;
    else if (n.is_scalar())
      shape = n.scalar_kind;
    else if (n.enumeration) {
      schema_enum enumeration;
      for (const auto& e : n.enumeration->data.entries) {
        const auto* canonical = n.enumeration->data.find(e.value);
        if (canonical == &e)
          enumeration.names.emplace_back(e.name.view());
        else
          enumeration.aliases.emplace(e.name.view(), canonical->name.view());
      }
      shape = std::move(enumeration);
    } else if (n.sequence) {
      schema_sequence sequence{link(n.element_node), n.sequence_identity
                                                         ? core::sequence_mode::identified
                                                         : core::sequence_mode::positional};
      if (n.sequence->data.fixed_extent != meta::cap::dynamic_sequence_size)
        sequence.extent = n.sequence->data.fixed_extent;
      shape = sequence;
    } else if (n.keyed) {
      const auto key = link(n.key_node);
      const auto mapped = n.mapped_node ? link(*n.mapped_node) : nodes.size();
      if (!n.mapped_node)
        nodes.emplace_back(core::value_kind::null);
      shape = schema_map{key, mapped};
    } else {
      schema_record record{n.guid, n.record_version};
      for (const auto& f : n.fields)
        record.fields.push_back({f.name, link(f.child), f.required});
      shape = std::move(record);
    }
    nodes[target] = std::move(shape);
  }
  auto schema = freeze_format(nodes, root);
  if (!schema)
    return unexpected{std::move(schema).error()};
  return format_plan{std::move(*schema), direct_io};
}

result<data_schema, schema_error> plan::export_schema() const {
  return detail::format_plan::for_root(*this).schema;
}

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
