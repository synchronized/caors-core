// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/yaml/document.h"
#include "../../data/path_edge.h"
#include "syntax.h"

namespace caors::serialization::yaml {
namespace {
using detail::node;
using detail::style;

// 键和身份在契约解码时确定。包装字段只区分注释位置，不增加逻辑路径步骤。
bool collect(node& v, const caors::value& root, value_path& path, caors::vector<annotation>& notes,
             const detail::bindings& keys, std::size_t& bad,
             annotation_target target = annotation_target::node) {
  if (!v.before.empty() || !v.side.empty() || !v.trailing.empty()) {
    if (!read_path(root, path) || (path.empty() && !v.children.empty() && !v.side.empty())) {
      bad = v.offset;
      return false;
    }
    notes.push_back({path, std::move(v.before), std::move(v.side), std::move(v.trailing), target});
  }
  bool wrapper = target == annotation_target::node && !path.empty() &&
                 std::holds_alternative<identity_step>(path.back());
  for (std::size_t i = 0; i < v.children.size(); ++i) {
    const auto index = i;
    if (v.form == style::mapping)
      ++i;
    auto& child = v.children[i];
    if (wrapper) {
      auto field = v.children[index].text == "$id" ? annotation_target::identity
                                                   : annotation_target::payload;
      if (!collect(child, root, path, notes, keys, bad, field))
        return false;
      continue;
    }
    if (auto it = keys.find(child.offset); it != keys.end())
      path.push_back(it->second);
    else if (v.form == style::mapping)
      path.emplace_back(property_step{v.children[index].text});
    else
      path.emplace_back(index_step{i});
    if (!collect(child, root, path, notes, keys, bad))
      return false;
    path.pop_back();
  }
  return true;
}

// 块式写出前的流式文本按不可变值的存储顺序生成。沿同一条路径同步访问语法节点。
node* locate(node& v, const caors::value& root, const annotation& note) {
  auto* current = &v;
  auto* logical = &root;
  for (std::size_t i = 0; i < note.path.size(); ++i) {
    const auto& step = note.path[i];
    auto edge = caors::detail::locate_edge(*logical, step);
    if (!edge)
      return nullptr;
    auto slot = current->form == style::mapping ? edge->index * 2 + 1 : edge->index;
    if (slot >= current->children.size())
      return nullptr;
    current = &current->children[slot];
    logical = edge->child;
    if (std::holds_alternative<identity_step>(step)) {
      const bool last = i + 1 == note.path.size();
      if (last && note.target == annotation_target::node)
        return current;
      if (current->children.size() != 4)
        return nullptr;
      current = &current->children[last && note.target == annotation_target::identity ? 1 : 3];
    }
  }
  return current;
}

bool same_step(const value_step& a, const value_step& b) {
  if (a.index() != b.index())
    return false;
  if (auto* field = std::get_if<property_step>(&a))
    return field->name == std::get<property_step>(b).name;
  if (auto* key = std::get_if<key_step>(&a))
    return key->key == std::get<key_step>(b).key;
  if (auto* id = std::get_if<identity_step>(&a))
    return id->identity == std::get<identity_step>(b).identity;
  if (auto* index = std::get_if<index_step>(&a))
    return index->index == std::get<index_step>(b).index;
  return false;
}

// 用操作意图而非值比较更新路径。相等的元素交换位置时也要交换注释。
bool update_or_remove(annotation& note, const patch_operation& op) {
  const auto n = op.path.size();
  if (note.path.size() <= n)
    return false;
  for (std::size_t i = 0; i < n; ++i)
    if (!same_step(note.path[i], op.path[i]))
      return false;
  if (std::holds_alternative<replace_value>(op.action))
    return true;
  if (auto* field = std::get_if<property_step>(&note.path[n])) {
    auto* x = std::get_if<record_remove>(&op.action);
    return x && x->name == field->name;
  }
  if (auto* key = std::get_if<key_step>(&note.path[n])) {
    if (auto* erase = std::get_if<map_remove>(&op.action))
      return erase->key == key->key;
    if (auto* erase = std::get_if<set_remove>(&op.action))
      return erase->element == key->key;
    return false;
  }
  if (auto* id = std::get_if<identity_step>(&note.path[n])) {
    auto* erase = std::get_if<sequence_remove>(&op.action);
    auto* src = erase ? std::get_if<identity_step>(&erase->source) : nullptr;
    return src && src->identity == id->identity;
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
result<caors::string> render(const caors::value& root, std::string_view flow,
                             value_format_limits limits, std::span<const annotation> notes = {}) {
  auto tree = detail::parser(flow, detail::syntax_limits(limits, flow.size())).read();
  if (!tree)
    return unexpected{tree.error().cause};
  for (auto& a : notes) {
    auto* v = locate(*tree, root, a);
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
  auto output = render(root, *flow, limits, notes);
  if (!output)
    return unexpected{schema_error{output.error(), schema.root()}};
  return std::move(*output);
}
}
result<document, value_format_error>
decode_document(const data_schema& schema, std::string_view text, value_format_limits limits) {
  node tree;
  detail::bindings keys;
  auto root = detail::decode_tree(schema, text, limits, tree, {}, &keys);
  if (!root)
    return unexpected{root.error()};
  value_path path;
  caors::vector<annotation> notes;
  std::size_t bad = 0;
  if (!collect(tree, *root, path, notes, keys, bad))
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
  return render(root, *flow, limits);
}
} // namespace caors::serialization::yaml
