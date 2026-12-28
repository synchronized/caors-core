// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/record_migration.h"
#include "caors/containers/map.h"
#include "caors/containers/set.h"
#include "caors/data/detail/sequence_draft.h"

#include <algorithm>

namespace caors::serialization {
namespace detail {
struct migration_step {
  data_schema source;
  data_schema target;
  record_revision revision;
  caors::map<caors::string, caors::string, std::less<>> edits;
  std::string_view mapped(caors::guid type, std::string_view name) const {
    if (type == revision.type) {
      const auto it = edits.find(name);
      if (it != edits.end())
        return it->second;
    }
    return name;
  }
};
struct record_migration_data {
  // steps 中 std::function 的析构代码也可能在插件内，所有者必须最后释放。
  std::shared_ptr<const void> callback_owner;
  caors::vector<migration_step> steps;
};
}
namespace {
using caors::value;
using caors::value_step;
using detail::migration_step;
using kind = caors::value_kind;
unexpected<migration_error> issue(error cause, caors::guid owner = {},
                                  std::string_view field = {}) {
  migration_error e{cause, owner};
  if (!field.empty())
    e.path.push_back(caors::property_step{caors::string{field}});
  return unexpected{std::move(e)};
}
const schema_field* field_of(const schema_record& r, std::string_view name) {
  auto it = std::ranges::lower_bound(r.fields, name, {}, &schema_field::name);
  return it != r.fields.end() && it->name == name ? &*it : nullptr;
}
const schema_record* record_of(const data_schema& schema, caors::guid id) {
  for (const auto& n : schema.nodes())
    if (auto* r = std::get_if<schema_record>(&n); r && r->type == id)
      return r;
  return nullptr;
}
const schema_case* branch_of(const schema_tagged& t, const caors::value_tag& tag) {
  auto it = std::ranges::find(t.cases, tag, &schema_case::tag);
  return it == t.cases.end() ? nullptr : &*it;
}
result<void, migration_error> compile(migration_step& s) {
  const auto& rev = s.revision;
  auto* old = record_of(s.source, rev.type);
  auto* next = record_of(s.target, rev.type);
  if (!old || !next)
    return issue(errc::missing_type, rev.type);
  if (!rev.type || !rev.from_version || rev.to_version <= rev.from_version ||
      rev.to_version - rev.from_version != 1 || old->version != rev.from_version ||
      next->version != rev.to_version)
    return issue(errc::invalid_argument, rev.type);
  if ((rev.transform &&
       (!rev.renames.empty() || !rev.removals.empty() || !rev.insertions.empty())) ||
      (rev.transform_path && !rev.transform))
    return issue(errc::invalid_argument, rev.type);
  for (const auto& r : rev.renames) {
    if (r.from == r.to || !field_of(*old, r.from) || !field_of(*next, r.to))
      return issue(errc::invalid_field, rev.type, r.from);
    if (!s.edits.emplace(r.from, r.to).second)
      return issue(errc::duplicate_field, rev.type, r.from);
  }
  for (const auto& name : rev.removals) {
    if (!field_of(*old, name))
      return issue(errc::invalid_field, rev.type, name);
    if (!s.edits.try_emplace(name).second)
      return issue(errc::duplicate_field, rev.type, name);
  }
  caors::set<std::string_view> inserted;
  for (const auto& f : rev.insertions) {
    const auto* dest = field_of(*next, f.name);
    if (!dest || field_of(*old, f.name))
      return issue(errc::invalid_field, rev.type, f.name);
    if (!inserted.insert(f.name).second)
      return issue(errc::duplicate_field, rev.type, f.name);
    const value_format_limits bounds{.max_nodes = SIZE_MAX,
                                     .max_depth = 256,
                                     .max_container_items = SIZE_MAX,
                                     .max_string_bytes = SIZE_MAX,
                                     .max_binary_bytes = SIZE_MAX};
    if (!s.target.sub_schema(dest->child).value().validate(f.content, bounds))
      return issue(errc::invalid_type, rev.type, f.name);
  }

  // 成对比较图节点。先登记再检查子边，共享子图和递归记录都只检查一次。
  using edge = std::pair<std::size_t, std::size_t>;
  caors::set<edge> visited;
  caors::vector<edge> edges;
  auto link = [&](std::size_t a, std::size_t b) {
    if (visited.emplace(a, b).second)
      edges.emplace_back(a, b);
  };
  link(s.source.root(), s.target.root());
  caors::map<caors::guid, std::size_t> target_records;
  for (std::size_t i = 0; i < s.target.nodes().size(); ++i)
    if (auto* r = std::get_if<schema_record>(&s.target.nodes()[i]); r && r->type)
      target_records.emplace(r->type, i);
  for (std::size_t i = 0; i < s.source.nodes().size(); ++i) {
    if (const auto* r = std::get_if<schema_record>(&s.source.nodes()[i]); r && r->type) {
      auto it = target_records.find(r->type);
      if (it != target_records.end())
        link(i, it->second);
    }
  }
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const auto [a, b] = edges[i];
    const auto& left = s.source.nodes()[a];
    const auto& right = s.target.nodes()[b];
    if (left.index() != right.index())
      return issue(errc::invalid_type, rev.type);
    if (auto* r = std::get_if<schema_record>(&left)) {
      const auto& dest = std::get<schema_record>(right);
      bool revised = r->type == rev.type;
      if (r->type != dest.type || (!revised && r->version != dest.version))
        return issue(errc::invalid_type, r->type);
      if (revised && rev.transform)
        continue;
      caors::set<std::string_view> names;
      for (const auto& f : r->fields) {
        auto mapped = s.mapped(r->type, f.name);
        if (mapped.empty())
          continue;
        auto* target = field_of(dest, mapped);
        if (!target)
          return issue(errc::invalid_field, r->type, f.name);
        if (target->required != f.required)
          return issue(errc::invalid_type, r->type, f.name);
        if (!names.insert(mapped).second || (revised && inserted.contains(mapped)))
          return issue(errc::duplicate_field, r->type, mapped);
        link(f.child, target->child);
      }
      for (const auto& f : dest.fields)
        if (!names.contains(f.name) &&
            (!revised || field_of(*r, f.name) || (f.required && !inserted.contains(f.name))))
          return issue(errc::invalid_field, r->type, f.name);
    } else if (auto* seq = std::get_if<schema_sequence>(&left)) {
      const auto& d = std::get<schema_sequence>(right);
      if (seq->mode != d.mode || seq->extent != d.extent)
        return issue(errc::invalid_type, rev.type);
      link(seq->element, d.element);
    } else if (auto* set = std::get_if<schema_set>(&left)) {
      link(set->element, std::get<schema_set>(right).element);
    } else if (auto* m = std::get_if<schema_map>(&left)) {
      const auto& d = std::get<schema_map>(right);
      link(m->key, d.key);
      link(m->mapped, d.mapped);
    } else if (auto* o = std::get_if<schema_optional>(&left))
      link(o->element, std::get<schema_optional>(right).element);
    else if (auto* t = std::get_if<schema_tagged>(&left)) {
      const auto& d = std::get<schema_tagged>(right);
      if (t->cases.size() != d.cases.size())
        return issue(errc::invalid_type, rev.type);
      for (const auto& c : t->cases) {
        auto* target = branch_of(d, c.tag);
        if (!target)
          return issue(errc::invalid_type, rev.type);
        link(c.child, target->child);
      }
    } else if (auto* e = std::get_if<schema_enum>(&left)) {
      const auto& d = std::get<schema_enum>(right);
      if (e->names != d.names || e->aliases != d.aliases)
        return issue(errc::invalid_type, rev.type);
    } else if (auto* k = std::get_if<kind>(&left)) {
      if (*k != std::get<kind>(right))
        return issue(errc::invalid_type, rev.type);
    } else if (auto* ref = std::get_if<schema_reference>(&left)) {
      if (*ref != std::get<schema_reference>(right))
        return issue(errc::invalid_type, rev.type);
    } else if (std::get<schema_opaque>(left).nullable != std::get<schema_opaque>(right).nullable)
      return issue(errc::invalid_type, rev.type);
  }
  return {};
}

const schema_node& nonnull(const data_schema& s, std::size_t i) {
  const auto& n = s.nodes()[i];
  if (auto* opt = std::get_if<schema_optional>(&n))
    return s.nodes()[opt->element];
  return n;
}
std::optional<std::size_t> descend(const data_schema& s, std::size_t i, const value_step& step) {
  const auto& n = nonnull(s, i);
  if (auto* r = std::get_if<schema_record>(&n)) {
    if (auto* p = std::get_if<caors::property_step>(&step))
      if (auto* f = field_of(*r, p->name))
        return f->child;
  } else if (auto* seq = std::get_if<schema_sequence>(&n)) {
    if (seq->mode == caors::sequence_mode::identified) {
      if (auto* p = std::get_if<caors::identity_step>(&step); p && p->identity)
        return seq->element;
    } else if (auto* p = std::get_if<caors::index_step>(&step);
               p && (!seq->extent || p->index < *seq->extent))
      return seq->element;
  } else if (auto* set = std::get_if<schema_set>(&n)) {
    if (auto* p = std::get_if<caors::key_step>(&step);
        p && s.sub_schema(set->element).value().validate(p->key))
      return set->element;
  } else if (auto* m = std::get_if<schema_map>(&n)) {
    if (auto* p = std::get_if<caors::key_step>(&step);
        p && s.sub_schema(m->key).value().validate(p->key))
      return m->mapped;
  } else if (auto* t = std::get_if<schema_tagged>(&n)) {
    if (auto* p = std::get_if<caors::tagged_step>(&step))
      if (auto* branch = branch_of(*t, p->tag))
        return branch->child;
  }
  return {};
}
bool valid_path(const data_schema& s, std::size_t index, std::span<const value_step> path) {
  for (const auto& step : path) {
    auto child = descend(s, index, step);
    if (!child)
      return false;
    index = *child;
  }
  return true;
}
migration_error diagnostic(const data_schema& s, schema_error e) {
  auto i = s.root();
  caors::guid owner{};
  for (const auto& step : e.path) {
    if (auto* r = std::get_if<schema_record>(&nonnull(s, i)))
      owner = r->type;
    auto child = descend(s, i, step);
    if (!child)
      break;
    i = *child;
  }
  if (auto* r = std::get_if<schema_record>(&nonnull(s, i)))
    owner = r->type;
  return {e.cause, owner, std::move(e.path)};
}
path_migration_result remap(const migration_step& s, std::span<const value_step> path) {
  using enum path_mapping_status;
  if (!valid_path(s.source, s.source.root(), path))
    return {unresolved, {}};
  path_migration_result result{unchanged, {}};
  auto index = s.source.root();
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto& step = path[i];
    if (auto* r = std::get_if<schema_record>(&nonnull(s.source, index));
        r && r->type == s.revision.type) {
      if (s.revision.transform) {
        if (!s.revision.transform_path)
          return {unresolved, {}};
        auto tail = s.revision.transform_path(path.subspan(i));
        if (tail.status == removed || tail.status == unresolved)
          return {tail.status, {}};
        if (tail.path.empty() || (tail.status != unchanged && tail.status != remapped))
          return {unresolved, {}};
        result.path.insert(result.path.end(), tail.path.begin(), tail.path.end());
        if (!valid_path(s.target, s.target.root(), result.path))
          return {unresolved, {}};
        if (tail.status == remapped)
          result.status = remapped;
        return result;
      }
      const auto& name = std::get<caors::property_step>(step).name;
      auto mapped = s.mapped(r->type, name);
      if (mapped.empty())
        return {removed, {}};
      if (mapped != name)
        result.status = remapped;
      result.path.emplace_back(caors::property_step{caors::string{mapped}});
    } else
      result.path.push_back(step);
    index = *descend(s.source, index, step);
  }
  return result;
}

using change = std::optional<value>;
using changed_result = result<change, migration_error>;
changed_result prefix(migration_error e, value_step step) {
  e.path.insert(e.path.begin(), std::move(step));
  return unexpected{std::move(e)};
}
changed_result published(result<value> result, caors::guid owner = {}) {
  if (!result)
    return issue(result.error(), owner);
  return change{std::move(*result)};
}
changed_result rewrite(const migration_step& s, std::size_t i, const value& v);

// 只读遍历时不复制集合。首次改动才创建可写副本。
template <typename Read, typename Step, typename Copy, typename Write, typename Publish>
changed_result rewrite_entries(const migration_step& s, std::size_t child, std::size_t count,
                               Read read, Step step, Copy copy, Write write, Publish publish) {
  std::optional<decltype(copy())> output;
  for (std::size_t i = 0; i < count; ++i) {
    auto edit = rewrite(s, child, read(i));
    if (!edit)
      return prefix(std::move(edit).error(), step(i));
    if (!*edit)
      continue;
    if (!output)
      output.emplace(copy());
    write(*output, i) = std::move(**edit);
  }
  return output ? published(publish(*output)) : changed_result{change{}};
}

changed_result rewrite(const migration_step& s, std::size_t i, const value& v) {
  const auto& n = nonnull(s.source, i);
  if (v.kind() == kind::null)
    return change{};
  if (auto* r = std::get_if<schema_record>(&n)) {
    const bool revised = r->type == s.revision.type;
    if (revised && s.revision.transform)
      return published(s.revision.transform(v), r->type);
    const auto& fields = v.as_record()->fields;
    std::optional<caors::vector<caors::record_field>> output;
    for (auto it = fields.begin(); it != fields.end(); ++it) {
      auto name = s.mapped(r->type, it->name);
      if (name.empty()) {
        if (!output)
          output.emplace(fields.begin(), it);
        continue;
      }
      auto edit = rewrite(s, field_of(*r, it->name)->child, it->content);
      if (!edit)
        return prefix(std::move(edit).error(), caors::property_step{it->name});
      if (!output && (name != it->name || *edit))
        output.emplace(fields.begin(), it);
      if (output)
        output->push_back({caors::string{name}, *edit ? std::move(**edit) : it->content});
    }
    if (revised && !s.revision.insertions.empty()) {
      if (!output)
        output = fields;
      output->insert(output->end(), s.revision.insertions.begin(), s.revision.insertions.end());
    }
    if (output)
      return published(value::record(r->type, *output), r->type);
  } else if (auto* seq = std::get_if<schema_sequence>(&n)) {
    const auto& items = *v.as_sequence();
    return rewrite_entries(
        s, seq->element, items.size(), [&](std::size_t i) -> const value& { return items[i]; },
        [&](std::size_t index) -> value_step {
          if (auto id = *items.identity_at(index))
            return caors::identity_step{id};
          return caors::index_step{index};
        },
        [&] { return caors::detail::sequence_draft{items}; },
        [](auto& entries, std::size_t i) -> value& { return entries[i]; },
        [](const auto& entries) { return entries.publish(); });
  } else if (auto* m = std::get_if<schema_map>(&n)) {
    const auto& items = v.as_map()->entries;
    return rewrite_entries(
        s, m->mapped, items.size(), [&](std::size_t i) -> const value& { return items[i].content; },
        [&](std::size_t i) { return caors::key_step{items[i].key}; }, [&] { return items; },
        [](auto& entries, std::size_t i) -> value& { return entries[i].content; },
        [](const auto& entries) { return value::map(entries); });
  } else if (auto* t = std::get_if<schema_tagged>(&n)) {
    const auto& tag = *v.as_tagged();
    auto edit = rewrite(s, branch_of(*t, tag.tag)->child, tag.content);
    if (!edit)
      return prefix(std::move(edit).error(), caors::tagged_step{tag.tag});
    if (*edit)
      return published(value::tagged(tag.tag, std::move(**edit)));
  }
  return change{};
}
} // namespace
result<record_migration, migration_error>
record_migration::build(std::span<const data_schema> snapshots,
                        std::span<const record_revision> revisions) {
  return build(snapshots, revisions, {});
}
result<record_migration, migration_error>
record_migration::build(std::span<const data_schema> snapshots,
                        std::span<const record_revision> revisions,
                        std::shared_ptr<const void> callback_owner) {
  if (snapshots.size() < 2 || revisions.size() != snapshots.size() - 1)
    return issue(errc::invalid_argument);
  auto data = std::make_shared<detail::record_migration_data>();
  data->callback_owner = std::move(callback_owner);
  for (std::size_t i = 0; i < revisions.size(); ++i) {
    auto& step =
        data->steps.emplace_back(migration_step{snapshots[i], snapshots[i + 1], revisions[i], {}});
    if (auto checked = compile(step); !checked)
      return unexpected{std::move(checked).error()};
  }
  return record_migration{std::move(data)};
}
result<value, migration_error> record_migration::migrate(const value& source,
                                                         migration_limits limits) const {
  if (!data_)
    return issue(errc::invalid_argument);
  value_format_limits budget{.max_nodes = limits.max_nodes,
                             .max_depth = limits.max_depth,
                             .max_container_items = SIZE_MAX,
                             .max_string_bytes = SIZE_MAX,
                             .max_binary_bytes = SIZE_MAX};
  const auto& first = data_->steps.front().source;
  if (auto checked = first.validate(source, budget); !checked)
    return unexpected{diagnostic(first, std::move(checked).error())};
  value current = source;
  for (const auto& step : data_->steps) {
    auto changed = rewrite(step, step.source.root(), current);
    if (!changed)
      return unexpected{std::move(changed).error()};
    if (*changed)
      current = std::move(**changed);
    if (auto checked = step.target.validate(current, budget); !checked)
      return unexpected{diagnostic(step.target, std::move(checked).error())};
  }
  return current;
}
path_migration_result record_migration::migrate_path(std::span<const value_step> path) const {
  using enum path_mapping_status;
  if (!data_)
    return {unresolved, {}};
  path_migration_result result{unchanged, {path.begin(), path.end()}};
  for (const auto& step : data_->steps) {
    auto next = remap(step, result.path);
    if (next.status == removed || next.status == unresolved)
      return next;
    if (next.status == remapped)
      result.status = remapped;
    result.path = std::move(next.path);
  }
  return result;
}
} // namespace caors::serialization
