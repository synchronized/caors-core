// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/map.h"
#include "caors/containers/set.h"
#include "plan_set_data.h"

#include "caors/serialization/error.h"

#include <algorithm>

namespace caors::serialization {
namespace {
using detail::plan_set_data;

// 冻结计划已验证透明表示链终止。导出只沿数据边读取，不调用原生转换。
std::size_t represented_node(const plan_set_data& plans, std::size_t index) {
  while (plans.nodes[index].representation)
    index = plans.nodes[index].element_node;
  return index;
}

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
void import_codec(const data_schema& schema, std::size_t root,
                  containers::vector<schema_node>& output) {
  containers::map<std::size_t, std::size_t> indices{{schema.root(), root}};
  containers::vector<std::size_t> pending{schema.root()};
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

bool equivalent(const containers::vector<schema_node>& nodes, std::size_t left, std::size_t right) {
  using pair = std::pair<std::size_t, std::size_t>;
  containers::set<pair> seen;
  containers::vector<pair> pending{{left, right}};
  while (!pending.empty()) {
    const auto [a, b] = pending.back();
    pending.pop_back();
    if (a == b || !seen.emplace(a, b).second)
      continue;
    auto lhs = nodes[a], rhs = nodes[b];
    containers::vector<std::size_t> children;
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

result<data_schema, schema_error> freeze_format(containers::vector<schema_node>& nodes,
                                                std::size_t root) {
  containers::map<identity::guid, std::size_t> named;
  containers::map<std::size_t, std::size_t> aliases;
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
  containers::vector<std::size_t> indices(nodes.size());
  containers::vector<schema_node> unique;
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

} // namespace

result<detail::format_plan, schema_error> detail::compile_format(const plan_set_data& data,
                                                                 std::size_t index) {
  bool direct_io = true;
  containers::map<std::size_t, std::size_t> indices;
  containers::vector<std::pair<std::size_t, std::size_t>> pending;
  containers::vector<schema_node> nodes;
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
    if (n.codec && n.codec.schema()) {
      import_codec(*n.codec.schema(), target, nodes);
      continue;
    }
    if (n.codec)
      shape = schema_opaque{n.codec.nullable()};
    else if (n.owner) {
      schema_tagged branches;
      for (const auto& c : n.candidates)
        branches.cases.push_back({caors::global_tag{c.tag}, link(c.child)});
      shape = schema_optional{nodes.size()};
      nodes.emplace_back(std::move(branches));
    } else if (n.variant) {
      schema_tagged branches;
      for (const auto& c : n.alternatives)
        branches.cases.push_back({caors::scoped_tag{n.guid, c.id}, link(c.child)});
      shape = std::move(branches);
    } else if (n.optional)
      shape = schema_optional{link(n.element_node)};
    else if (n.reference)
      shape = caors::value_kind::guid;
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
                                                         ? caors::sequence_mode::identified
                                                         : caors::sequence_mode::positional};
      if (n.sequence->data.fixed_extent != meta::cap::dynamic_sequence_size)
        sequence.extent = n.sequence->data.fixed_extent;
      shape = sequence;
    } else if (n.keyed) {
      const auto key = link(n.key_node);
      const auto mapped = n.mapped_node ? link(*n.mapped_node) : nodes.size();
      if (!n.mapped_node)
        nodes.emplace_back(caors::value_kind::null);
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

} // namespace caors::serialization
