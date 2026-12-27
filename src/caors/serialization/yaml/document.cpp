// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/yaml/document.h"
#include "syntax.h"

namespace caors::serialization::yaml {
namespace {
using detail::node;
using detail::style;

// 数据节点只沿普通记录和位置序列寻址。拒绝给包装字段或已丢弃的未知字段挂注释。
bool collect(node& v, const caors::value& root, value_path& path, caors::vector<annotation>& notes,
             std::size_t& bad) {
  if (!v.before.empty() || !v.side.empty() || !v.trailing.empty()) {
    if (!read_path(root, path) || (path.empty() && !v.children.empty() && !v.side.empty())) {
      bad = v.offset;
      return false;
    }
    notes.push_back({path, std::move(v.before), std::move(v.side), std::move(v.trailing)});
  }
  for (std::size_t i = 0; i < v.children.size(); ++i) {
    if (v.form == style::mapping) {
      path.emplace_back(property_step{v.children[i].text});
      ++i;
    } else
      path.emplace_back(index_step{i});
    if (!collect(v.children[i], root, path, notes, bad))
      return false;
    path.pop_back();
  }
  return true;
}

node* locate(node& v, const value_path& path) {
  auto* current = &v;
  for (auto& step : path) {
    auto& children = current->children;
    if (auto* index = std::get_if<index_step>(&step)) {
      if (current->form != style::sequence || index->index >= children.size())
        return nullptr;
      current = &children[index->index];
    } else {
      if (current->form != style::mapping)
        return nullptr;
      auto& name = std::get<property_step>(step).name;
      std::size_t k = 0;
      while (k < children.size() && children[k].text != name)
        k += 2;
      if (k == children.size())
        return nullptr;
      current = &children[k + 1];
    }
  }
  return current;
}

// 用操作意图而非值比较更新路径。相等的元素交换位置时也要交换注释。
bool update_or_remove(annotation& note, const patch_operation& op) {
  const auto n = op.path.size();
  if (note.path.size() <= n)
    return false;
  for (std::size_t i = 0; i < n; ++i) {
    if (auto* field = std::get_if<property_step>(&note.path[i])) {
      auto* other = std::get_if<property_step>(&op.path[i]);
      if (!other || field->name != other->name)
        return false;
    } else {
      auto* other = std::get_if<index_step>(&op.path[i]);
      if (!other || std::get<index_step>(note.path[i]).index != other->index)
        return false;
    }
  }
  if (std::holds_alternative<replace_value>(op.action))
    return true;
  if (auto* field = std::get_if<property_step>(&note.path[n])) {
    auto* x = std::get_if<record_remove>(&op.action);
    return x && x->name == field->name;
  }
  auto& index = std::get<index_step>(note.path[n]).index;
  if (auto* insert = std::get_if<sequence_insert>(&op.action)) {
    if (index >= insert->index)
      ++index;
  } else if (auto* erase = std::get_if<sequence_remove>(&op.action)) {
    auto* src = std::get_if<index_step>(&erase->source);
    if (!src)
      return false;
    if (index == src->index)
      return true;
    if (index > src->index)
      --index;
  } else if (auto* move = std::get_if<sequence_move>(&op.action)) {
    auto* src = std::get_if<index_step>(&move->source);
    if (!src)
      return false;
    if (index == src->index)
      index = move->destination;
    else {
      if (index > src->index)
        --index;
      if (index >= move->destination)
        ++index;
    }
  }
  return false;
}
result<caors::string> render(std::string_view flow, value_format_limits limits,
                             std::span<const annotation> notes = {}) {
  auto tree = detail::parser(flow, detail::syntax_limits(limits, flow.size())).read();
  if (!tree)
    return unexpected{tree.error().cause};
  for (auto& a : notes) {
    auto* v = locate(*tree, a.path);
    if (!v)
      return unexpected{error{errc::invalid_field}};
    v->before = a.before;
    v->side = a.side;
    v->trailing = a.trailing;
  }
  return detail::writer(limits.max_bytes).write(*tree);
}
result<caors::string, schema_error> render_checked(const data_schema& schema,
                                                   const caors::value& root,
                                                   value_format_limits limits,
                                                   std::span<const annotation> notes = {}) {
  auto flow = encode(schema, root, limits);
  if (!flow)
    return unexpected{flow.error()};
  auto output = render(*flow, limits, notes);
  if (!output)
    return unexpected{schema_error{output.error(), schema.root()}};
  return std::move(*output);
}
}
result<document, value_format_error>
decode_document(const data_schema& schema, std::string_view text, value_format_limits limits) {
  node tree;
  auto root = detail::decode_tree(schema, text, limits, tree);
  if (!root)
    return unexpected{root.error()};
  value_path path;
  caors::vector<annotation> notes;
  std::size_t bad = 0;
  if (!collect(tree, *root, path, notes, bad))
    return unexpected{value_format_error{errc::unsupported, bad}};
  return document{std::move(*root), std::move(notes)};
}
result<document, value_patch_error> document::apply(std::span<const patch_operation> patch) const {
  auto root = apply_patch(root_, patch);
  if (!root)
    return unexpected{root.error()};
  auto notes = notes_;
  for (const auto& op : patch) {
    // 移动和删除均相对于上一步的结果。
    auto keep = notes.begin();
    for (auto current = notes.begin(); current != notes.end(); ++current) {
      if (update_or_remove(*current, op))
        continue;
      if (keep != current)
        *keep = std::move(*current);
      ++keep;
    }
    notes.erase(keep, notes.end());
  }
  return document{std::move(*root), std::move(notes)};
}
result<caors::string, schema_error> encode(const data_schema& schema, const document& doc,
                                           value_format_limits limits) {
  return render_checked(schema, doc.root(), limits, doc.annotations());
}
result<caors::string, schema_error>
encode_block(const data_schema& schema, const caors::value& root, value_format_limits limits) {
  return render_checked(schema, root, limits);
}
result<caors::string> encode_block(const caors::value& root, value_format_limits limits) {
  auto flow = encode(root, limits);
  if (!flow)
    return unexpected{flow.error()};
  return render(*flow, limits);
}
} // namespace caors::serialization::yaml
