// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/reader.h"
#include "write_value.h"

namespace caors::serialization::detail {
error write_logical_value(writer& out, const core::value& v) {
  if (auto* r = v.as_record()) {
    if (auto e = out.begin_record(r->type, r->fields.size()))
      return e;
    for (const auto& f : r->fields) {
      if (auto e = out.field(f.name))
        return e;
      if (auto e = write_logical_value(out, f.content))
        return e;
    }
    return out.end_record();
  }
  if (auto* s = v.as_sequence()) {
    if (auto e = out.begin_sequence(s->mode, s->elements.size()))
      return e;
    for (const auto& item : s->elements) {
      if (item.identity)
        if (auto e = out.element_identity(item.identity))
          return e;
      if (auto e = write_logical_value(out, item.content))
        return e;
    }
    return out.end_sequence();
  }
  if (auto* m = v.as_map()) {
    if (auto e = out.begin_map(m->entries.size()))
      return e;
    for (const auto& item : m->entries) {
      if (auto e = out.key(item.key))
        return e;
      if (auto e = write_logical_value(out, item.content))
        return e;
    }
    return out.end_map();
  }
  if (auto* t = v.as_tagged()) {
    if (auto e = out.begin_tagged(t->tag))
      return e;
    if (auto e = write_logical_value(out, t->content))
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
  if (auto* id = v.get_if<base::guid>())
    return out.write_guid(*id);
  if (auto* s = v.as_string())
    return out.write_string(*s);
  if (auto* b = v.get_if<core::shared_byte_buffer>())
    return out.write_binary(b->view());
  return out.write_null();
}
} // namespace caors::serialization::detail

namespace caors::serialization {
result<polymorphic_envelope> read_polymorphic_envelope(reader_node input,
                                                       std::string_view type_field,
                                                       std::string_view value_field) {
  if (input.kind() != core::value_kind::record)
    return unexpected{error{errc::invalid_argument}};
  auto type = input.find(type_field.empty() ? "$type" : type_field);
  auto payload = input.find(value_field.empty() ? "$value" : value_field);
  if (!type || !payload)
    return unexpected{error{errc::not_found}};
  auto text = type->string();
  auto id = text ? base::guid::parse(*text) : std::nullopt;
  if (!id || id->is_nil())
    return unexpected{error{errc::invalid_type}};
  return polymorphic_envelope{base::type_guid{*id}, *payload};
}

result<core::value> reader_node::materialize() const {
  if (value_)
    return *value_;
  if (index_->kind == core::value_kind::record) {
    base::vector<core::record_field> fields;
    fields.reserve(index_->children.size());
    for (const auto& child : index_->children) {
      auto content = child.node.materialize();
      if (!content)
        return unexpected{content.error()};
      fields.push_back({base::string{child.name}, std::move(*content)});
    }
    return core::value::record(index_->type, fields);
  }
  base::vector<core::sequence_element> elements;
  elements.reserve(index_->children.size());
  for (const auto& child : index_->children) {
    auto content = child.node.materialize();
    if (!content)
      return unexpected{content.error()};
    elements.push_back({{}, std::move(*content)});
  }
  return core::value::sequence(core::sequence_mode::positional, elements);
}
} // namespace caors::serialization
