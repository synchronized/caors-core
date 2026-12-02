// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/plan_set.h"

namespace caors::serialization {
namespace {
error write_node(logical::writer& out, const core::value& v) {
  if (auto* r = v.as_record()) {
    if (auto e = out.begin_record(r->type, r->fields.size()))
      return e;
    for (const auto& f : r->fields) {
      if (auto e = out.field(f.name))
        return e;
      if (auto e = write_node(out, f.content))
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
      if (auto e = write_node(out, item.content))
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
      if (auto e = write_node(out, item.content))
        return e;
    }
    return out.end_map();
  }
  if (auto* t = v.as_tagged()) {
    if (auto e = out.begin_tagged(t->tag))
      return e;
    if (auto e = write_node(out, t->content))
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
} // namespace
result<void, plan_error> plan::write(logical::writer& output, meta::const_any_ref root,
                                     execution_options options) const {
  auto v = capture(meta::detail::any_ref_access::read_only(root), options);
  if (!v)
    return unexpected{std::move(v).error()};
  if (auto cause = write_node(output, *v))
    return unexpected{plan_error{cause}};
  return {};
}
} // namespace caors::serialization
