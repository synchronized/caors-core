// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/reader.h"
#include "write_value.h"

namespace caors::serialization::detail {
error write_logical_value(writer& out, const caors::value& v) {
  if (auto* r = v.as_record()) {
    if (auto e = out.begin_record(r->type, r->fields.size()); e.failed())
      return e;
    for (const auto& f : r->fields) {
      if (auto e = out.field(f.name); e.failed())
        return e;
      if (auto e = write_logical_value(out, f.content); e.failed())
        return e;
    }
    return out.end_record();
  }
  if (auto* s = v.as_sequence()) {
    if (auto e = out.begin_sequence(s->mode, s->size()); e.failed())
      return e;
    for (std::size_t i = 0; i < s->size(); ++i) {
      if (s->mode == caors::sequence_mode::identified)
        if (auto e = out.element_identity(*s->identity_at(i)); e.failed())
          return e;
      if (auto e = write_logical_value(out, (*s)[i]); e.failed())
        return e;
    }
    return out.end_sequence();
  }
  if (auto* set = v.as_set()) {
    if (auto e = out.begin_set(set->elements.size()); e.failed())
      return e;
    for (const auto& item : set->elements)
      if (auto e = write_logical_value(out, item); e.failed())
        return e;
    return out.end_set();
  }
  if (auto* m = v.as_map()) {
    if (auto e = out.begin_map(m->entries.size()); e.failed())
      return e;
    for (const auto& item : m->entries) {
      if (auto e = out.key(item.key); e.failed())
        return e;
      if (auto e = write_logical_value(out, item.content); e.failed())
        return e;
    }
    return out.end_map();
  }
  if (auto* t = v.as_tagged()) {
    if (auto e = out.begin_tagged(t->tag); e.failed())
      return e;
    if (auto e = write_logical_value(out, t->content); e.failed())
      return e;
    return out.end_tagged();
  }
  if (auto* b = v.get_if<bool>())
    return out.write_bool(*b);
  if (auto* n = v.get_if<std::int64_t>())
    return out.write_i64(*n);
  if (auto* n = v.get_if<std::uint64_t>())
    return out.write_u64(*n);
  if (auto* n = v.get_if<float>())
    return out.write_f32(*n);
  if (auto* n = v.get_if<double>())
    return out.write_f64(*n);
  if (auto* id = v.get_if<caors::guid>())
    return out.write_guid(*id);
  if (auto* s = v.as_string())
    return out.write_string(*s);
  if (auto* b = v.get_if<caors::shared_byte_buffer>())
    return out.write_binary(b->view());
  return out.write_null();
}
} // namespace caors::serialization::detail

namespace caors::serialization {
result<caors::value> reader_node::materialize() const {
  if (value_)
    return *value_;
  if (index_->kind == caors::value_kind::record) {
    caors::vector<caors::record_field> fields;
    fields.reserve(index_->children.size());
    for (const auto& child : index_->children) {
      auto content = child.node.materialize();
      if (!content)
        return unexpected{content.error()};
      fields.push_back({caors::string{child.name}, std::move(*content)});
    }
    return caors::value::record(index_->type, fields);
  }
  caors::vector<caors::sequence_element> elements;
  elements.reserve(index_->children.size());
  for (const auto& child : index_->children) {
    auto content = child.node.materialize();
    if (!content)
      return unexpected{content.error()};
    elements.push_back({{}, std::move(*content)});
  }
  return caors::value::sequence(caors::sequence_mode::positional, elements);
}
} // namespace caors::serialization
