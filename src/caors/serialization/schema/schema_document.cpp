// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/data_schema.h"

#include "caors/serialization/error.h"
#include <algorithm>
#include <array>
#include <limits>

namespace caors::serialization {
namespace {
using caors::value;
using kind = caors::value_kind;
using items = caors::vector<value>;
constexpr std::array<std::string_view, 9> scalar_names{"null", "bool", "i64",    "u64",   "f32",
                                                       "f64",  "guid", "string", "binary"};

constexpr auto reference_storage =
    scalar_names[static_cast<std::size_t>(schema_reference::storage)];

value list(const items& values) { return value::sequence(values).value(); }
value tuple(std::initializer_list<value> values) { return value::sequence(values).value(); }
value encode_node(const schema_node& node) {
  if (auto* scalar = std::get_if<kind>(&node))
    return tuple({value::text(scalar_names[static_cast<std::size_t>(*scalar)]).value()});
  if (auto* r = std::get_if<schema_record>(&node)) {
    items fields;
    for (const auto& f : r->fields)
      fields.push_back(tuple({value::text(f.name).value(), value{f.child}, value{f.required}}));
    return tuple({value::text("record").value(), value{r->type}, value{r->version}, list(fields)});
  }
  if (auto* s = std::get_if<schema_sequence>(&node))
    return tuple({value::text("sequence").value(), value{s->element},
                  value{s->mode == caors::sequence_mode::identified},
                  s->extent ? value{*s->extent} : value{}});
  if (auto* ref = std::get_if<schema_reference>(&node))
    return tuple({value::text("reference").value(), value{ref->domain.value()},
                  value{ref->target.value()}, value::text(reference_storage).value()});
  if (auto* s = std::get_if<schema_set>(&node))
    return tuple({value::text("set").value(), value{s->element}});
  if (auto* m = std::get_if<schema_map>(&node))
    return tuple({value::text("map").value(), value{m->key}, value{m->mapped}});
  if (auto* o = std::get_if<schema_optional>(&node))
    return tuple({value::text("optional").value(), value{o->element}});
  if (auto* e = std::get_if<schema_enum>(&node)) {
    items names, aliases;
    for (const auto& n : e->names)
      names.push_back(value::text(n).value());
    for (const auto& [alias, name] : e->aliases)
      aliases.push_back(tuple({value::text(alias).value(), value::text(name).value()}));
    return tuple({value::text("enum").value(), list(names), list(aliases)});
  }
  if (auto* t = std::get_if<schema_tagged>(&node)) {
    items cases;
    for (const auto& c : t->cases)
      cases.push_back(caors::value::tagged(c.tag, value{c.child}).value());
    return tuple({value::text("tagged").value(), list(cases)});
  }
  return tuple({value::text("opaque").value(), value{std::get<schema_opaque>(node).nullable}});
}

const caors::value_sequence* array(const value& v) {
  auto* s = v.as_sequence();
  return s && s->mode() == caors::sequence_mode::positional ? s : nullptr;
}
template <typename T> bool number(const value& v, T& out) {
  const auto* n = v.get_if<std::uint64_t>();
  if (!n || *n > (std::numeric_limits<T>::max)())
    return false;
  out = static_cast<T>(*n);
  return true;
}
std::optional<schema_node> decode_node(const value& v) {
  const auto* members = array(v);
  if (!members || members->empty())
    return {};
  const auto at = [&](std::size_t i) -> const value& { return (*members)[i]; };
  const auto* name = at(0).as_string();
  if (!name)
    return {};
  const auto size = members->size();
  const auto scalar = std::ranges::find(scalar_names, std::string_view{*name});
  if (size == 1 && scalar != scalar_names.end())
    return static_cast<kind>(scalar - scalar_names.begin());
  if (*name == "record" && size == 4) {
    schema_record record;
    auto* id = at(1).get_if<caors::guid>();
    auto* fields = array(at(3));
    if (!id || !number(at(2), record.version) || !fields)
      return {};
    record.type = *id;
    for (const auto& f : fields->values()) {
      auto* row = array(f);
      if (!row || row->size() != 3)
        return {};
      auto* field = (*row)[0].as_string();
      auto* required = (*row)[2].get_if<bool>();
      std::size_t child{};
      if (!field || !required || !number((*row)[1], child))
        return {};
      record.fields.push_back({*field, child, *required});
    }
    return record;
  }
  if (*name == "sequence" && size == 4) {
    schema_sequence s{};
    auto* identified = at(2).get_if<bool>();
    if (!number(at(1), s.element) || !identified)
      return {};
    s.mode = *identified ? caors::sequence_mode::identified : caors::sequence_mode::positional;
    if (at(3).kind() != kind::null && !number(at(3), s.extent.emplace()))
      return {};
    return s;
  }
  if (*name == "reference" && size == 4) {
    const auto* domain = at(1).get_if<caors::guid>();
    const auto* target = at(2).get_if<caors::guid>();
    const auto* storage = at(3).as_string();
    if (domain && target && storage && *storage == reference_storage)
      return schema_reference{caors::stable_type_id{*domain}, caors::stable_type_id{*target}};
  }
  if (*name == "set" && size == 2) {
    schema_set set{};
    if (number(at(1), set.element))
      return set;
  }
  if (*name == "map" && size == 3) {
    schema_map m{};
    if (number(at(1), m.key) && number(at(2), m.mapped))
      return m;
  }
  if (*name == "optional" && size == 2) {
    schema_optional o{};
    if (number(at(1), o.element))
      return o;
  }
  if (*name == "enum" && size == 3) {
    const auto* names = array(at(1));
    const auto* aliases = array(at(2));
    if (!names || !aliases)
      return {};
    schema_enum e;
    for (const auto& n : names->values()) {
      if (!n.as_string())
        return {};
      e.names.push_back(*n.as_string());
    }
    for (const auto& a : aliases->values()) {
      const auto* row = array(a);
      if (!row || row->size() != 2)
        return {};
      const auto* alias = (*row)[0].as_string();
      const auto* canonical = (*row)[1].as_string();
      if (!alias || !canonical || !e.aliases.emplace(*alias, *canonical).second)
        return {};
    }
    return e;
  }
  if (*name == "tagged" && size == 2) {
    auto* cases = array(at(1));
    if (!cases)
      return {};
    schema_tagged t;
    for (const auto& c : cases->values()) {
      auto* tag = c.as_tagged();
      std::size_t child{};
      if (!tag || !number(tag->content, child))
        return {};
      t.cases.push_back({tag->tag, child});
    }
    return t;
  }
  if (*name == "opaque" && size == 2 && at(1).get_if<bool>())
    return schema_opaque{*at(1).get_if<bool>()};
  return {};
}
} // namespace

result<caors::value> encode_schema(const data_schema& schema) {
  items nodes;
  unsigned version = 1;
  for (const auto& node : schema.nodes()) {
    if (std::holds_alternative<schema_reference>(node))
      version = 3;
    else if (version < 2 && std::holds_alternative<schema_set>(node))
      version = 2;
    nodes.push_back(encode_node(node));
  }
  return tuple(
      {value::text("caors.schema").value(), value{version}, value{schema.root()}, list(nodes)});
}

result<data_schema, schema_error> decode_schema(const value& document) {
  const auto* header = array(document);
  if (!header || header->size() != 4)
    return unexpected{schema_error{errc::invalid_argument}};
  const auto* name = (*header)[0].as_string();
  const auto* version = (*header)[1].get_if<std::uint64_t>();
  if (!name || *name != "caors.schema" || !version || (*version < 1 || *version > 3))
    return unexpected{schema_error{errc::unsupported}};
  const auto* rows = array((*header)[3]);
  std::size_t root{};
  if (!rows || !number((*header)[2], root))
    return unexpected{schema_error{errc::invalid_argument}};
  caors::vector<schema_node> nodes;
  for (const auto& row : rows->values()) {
    auto node = decode_node(row);
    if (!node || (*version < 3 && std::holds_alternative<schema_reference>(*node)) ||
        (*version == 1 && std::holds_alternative<schema_set>(*node)))
      return unexpected{schema_error{errc::invalid_argument, nodes.size()}};
    nodes.push_back(std::move(*node));
  }
  return data_schema::build(nodes, root);
}
} // namespace caors::serialization
