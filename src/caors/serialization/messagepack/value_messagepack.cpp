// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../detail/guided_decode.h"
#include "../detail/value_container.h"
#include "caors/containers/deque.h"
#include "caors/containers/set.h"
#include "caors/data/numeric.h"
#include "caors/serialization/canonical.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/messagepack/value.h"
#include "messagepack_cursor.h"
#include "messagepack_output.h"
#include <cmath>
#include <limits>

namespace caors::serialization {
namespace {
namespace mp = detail::mp;
using caors::value;
// 数组信封区分命名记录、两种序列和两种分支。普通 map 始终对应严格键映射。
enum class wrapper : std::uint8_t {
  record = 0,
  positional = 1,
  identified = 2,
  global = 3,
  scoped = 4,
  set = 5
};
constexpr std::string_view signature = "caors.value";
error large() { return std::make_error_code(std::errc::value_too_large); }

class encoder {
public:
  explicit encoder(value_format_limits limits, bool canonical = false)
      : canonical_(canonical), limits_(limits) {}
  result<caors::shared_byte_buffer> run(const value& v, const data_schema* schema = nullptr) {
    if (limits_.max_depth > 256)
      return unexpected{error{errc::invalid_argument}};
    if (schema) {
      if (auto checked = schema->validate(v, limits_); !checked)
        return unexpected{checked.error().cause};
      schema_ = schema->nodes();
      if (auto e = guided(schema->root(), v, 1); e.failed())
        return unexpected{e};
    } else {
      byte(0x93);
      if (auto e = mp::append_string(out_, signature); e.failed())
        return unexpected{e};
      const auto version = out_.size();
      byte(1);
      if (auto e = node(v, 1); e.failed())
        return unexpected{e};
      if (has_set_)
        out_[version] = std::byte{2};
    }
    if (out_.size() > limits_.max_bytes)
      return unexpected{large()};
    return std::move(out_).freeze();
  }

private:
  // 仅规范编码折叠零和 NaN，普通传输保留原始位，包括 NaN 载荷。
  template <typename U> void floating(U bits, U exponent, U quiet_nan) {
    if (canonical_) {
      const auto magnitude = bits & (std::numeric_limits<U>::max() >> 1);
      if (magnitude == 0)
        bits = 0;
      else if (magnitude > exponent)
        bits = quiet_nan;
    }
    mp::append_big_endian(out_, bits);
  }
  bool has_set_ = false;
  bool canonical_;
  void byte(std::uint8_t b) { mp::append_byte(out_, b); }
  void guid(caors::guid id) {
    byte(0xd8);
    byte(1);
    out_.append(std::as_bytes(std::span{id.bytes()}));
  }
  bool room(std::size_t count) const {
    return out_.size() <= limits_.max_bytes && count <= limits_.max_bytes - out_.size();
  }
  error text(std::string_view s) {
    if (s.size() > limits_.max_string_bytes || !room(s.size()))
      return large();
    return mp::append_string(out_, s);
  }
  void wrapped(wrapper w, std::uint8_t count) {
    byte(0x90U | count);
    byte(static_cast<std::uint8_t>(w));
  }
  error container(bool map, std::size_t count) {
    if (count > limits_.max_container_items || count > limits_.max_nodes)
      return large();
    return mp::append_size(out_, count, map ? 0x80 : 0x90, map ? 0xde : 0xdc, map ? 0xdf : 0xdd);
  }
  error guided(std::size_t index, const value& v, std::size_t depth) {
    if (!room(1))
      return large();
    const auto& shape = schema_[index];
    if (auto* opt = std::get_if<schema_optional>(&shape); opt && v.kind() != caors::value_kind::null)
      return guided(opt->element, v, depth);
    if (std::holds_alternative<schema_opaque>(shape))
      return node(v, depth);
    if (auto* r = v.as_record()) {
      const auto& fields = std::get<schema_record>(shape).fields;
      if (auto e = container(true, r->fields.size()); e.failed())
        return e;
      for (const auto& f : r->fields) {
        if (auto e = text(f.name); e.failed())
          return e;
        const auto it = std::ranges::lower_bound(fields, f.name, {}, &schema_field::name);
        if (auto e = guided(it->child, f.content, depth + 1); e.failed())
          return e;
      }
      return {};
    }
    if (auto* seq = v.as_sequence()) {
      if (auto e = container(false, seq->size()); e.failed())
        return e;
      const auto child = std::get<schema_sequence>(shape).element;
      for (std::size_t i = 0; i < seq->size(); ++i) {
        if (seq->mode() == caors::sequence_mode::identified) {
          byte(0x92);
          guid(*seq->identity_at(i));
        }
        if (auto e = guided(child, (*seq)[i], depth + 1); e.failed())
          return e;
      }
      return {};
    }
    if (auto* set = v.as_set()) {
      if (auto e = container(false, set->elements.size()); e.failed())
        return e;
      const auto child = std::get<schema_set>(shape).element;
      for (const auto& item : set->elements)
        if (auto e = guided(child, item, depth + 1); e.failed())
          return e;
      return {};
    }
    if (auto* m = v.as_map()) {
      const auto& def = std::get<schema_map>(shape);
      if (auto e = container(true, m->entries.size()); e.failed())
        return e;
      for (const auto& item : m->entries) {
        if (auto e = guided(def.key, item.key, depth + 1); e.failed())
          return e;
        if (auto e = guided(def.mapped, item.content, depth + 1); e.failed())
          return e;
      }
      return {};
    }
    if (auto* t = v.as_tagged()) {
      byte(0x92);
      if (auto* g = std::get_if<caors::global_tag>(&t->tag))
        guid(g->id);
      else
        mp::append_unsigned(out_, std::get<caors::scoped_tag>(t->tag).id);
      const auto& cases = std::get<schema_tagged>(shape).cases;
      return guided(std::ranges::find(cases, t->tag, &schema_case::tag)->child, t->content,
                    depth + 1);
    }
    if (auto* id = v.get_if<caors::guid>()) {
      std::array<char, caors::guid::text_size> buf;
      return text(id->format_to(buf));
    }
    if (auto* n = v.get_if<std::int64_t>()) {
      mp::append_signed(out_, *n);
      return {};
    }
    return node(v, depth);
  }
  error node(const value& v, std::size_t depth) {
    if (depth > limits_.max_depth)
      return errc::recursion_limit;
    if (!limits_.max_nodes || !room(1))
      return large();
    --limits_.max_nodes;
    if (auto* flag = v.get_if<bool>())
      byte(*flag ? 0xc3 : 0xc2);
    else if (auto* signed_value = v.get_if<std::int64_t>()) {
      if (*signed_value < 0)
        mp::append_signed(out_, *signed_value);
      else {
        byte(0xd3);
        mp::append_big_endian(out_, static_cast<std::uint64_t>(*signed_value));
      }
    } else if (auto* unsigned_value = v.get_if<std::uint64_t>())
      mp::append_unsigned(out_, *unsigned_value);
    else if (auto* single = v.get_if<float>()) {
      byte(0xca);
      floating<std::uint32_t>(std::bit_cast<std::uint32_t>(*single), 0x7f800000U, 0x7fc00000U);
    } else if (auto* wide = v.get_if<double>()) {
      byte(0xcb);
      floating<std::uint64_t>(std::bit_cast<std::uint64_t>(*wide), 0x7ff0000000000000ULL,
                              0x7ff8000000000000ULL);
    } else if (auto* id = v.get_if<caors::guid>())
      guid(*id);
    else if (auto* str = v.as_string())
      return text(*str);
    else if (auto* b = v.get_if<caors::shared_byte_buffer>()) {
      auto bytes = b->view();
      auto n = bytes.size();
      if (n > limits_.max_binary_bytes || n > UINT32_MAX || !room(n))
        return large();
      if (n <= UINT8_MAX) {
        byte(0xc4);
        byte(static_cast<std::uint8_t>(n));
      } else if (n <= UINT16_MAX) {
        byte(0xc5);
        mp::append_big_endian(out_, static_cast<std::uint16_t>(n));
      } else {
        byte(0xc6);
        mp::append_big_endian(out_, static_cast<std::uint32_t>(n));
      }
      out_.append(bytes);
    } else if (auto* r = v.as_record()) {
      wrapped(wrapper::record, 3);
      guid(r->type);
      if (auto e = container(true, r->fields.size()); e.failed())
        return e;
      for (const auto& f : r->fields) {
        if (auto e = text(f.name); e.failed())
          return e;
        if (auto e = node(f.content, depth + 1); e.failed())
          return e;
      }
    } else if (auto* s = v.as_sequence()) {
      const bool ids = s->mode() == caors::sequence_mode::identified;
      wrapped(ids ? wrapper::identified : wrapper::positional, 2);
      if (auto e = container(false, s->size()); e.failed())
        return e;
      for (std::size_t i = 0; i < s->size(); ++i) {
        if (ids) {
          byte(0x92);
          guid(*s->identity_at(i));
        }
        if (auto e = node((*s)[i], depth + 1); e.failed())
          return e;
      }
    } else if (auto* set = v.as_set()) {
      has_set_ = true;
      wrapped(wrapper::set, 2);
      if (auto e = container(false, set->elements.size()); e.failed())
        return e;
      for (const auto& item : set->elements)
        if (auto e = node(item, depth + 1); e.failed())
          return e;
    } else if (auto* m = v.as_map()) {
      if (auto e = container(true, m->entries.size()); e.failed())
        return e;
      for (const auto& item : m->entries) {
        if (auto e = node(item.key, depth + 1); e.failed())
          return e;
        if (auto e = node(item.content, depth + 1); e.failed())
          return e;
      }
    } else if (auto* t = v.as_tagged()) {
      if (auto* g = std::get_if<caors::global_tag>(&t->tag)) {
        wrapped(wrapper::global, 3);
        guid(g->id);
      } else {
        const auto& tag = std::get<caors::scoped_tag>(t->tag);
        wrapped(wrapper::scoped, 4);
        guid(tag.domain);
        mp::append_unsigned(out_, tag.id);
      }
      return node(t->content, depth + 1);
    } else
      byte(0xc0);
    return {};
  }
  std::span<const schema_node> schema_;
  value_format_limits limits_;
  caors::byte_buffer out_;
};

class decoder {
public:
  decoder(std::span<const std::byte> b, value_format_limits limits, detail::decode_path path = {})
      : input_(b, (std::max)(limits.max_string_bytes, signature.size()),
               (std::max<std::size_t>)(limits.max_container_items, 4)),
        length_(b.size()), limits_(limits), path_(path) {}
  result<value, value_format_error> run(const data_schema* schema = nullptr) {
    if (limits_.max_depth > 256)
      return unexpected{value_format_error{errc::invalid_argument, 0}};
    if (length_ > limits_.max_bytes)
      return unexpected{value_format_error{large(), 0}};
    if (schema) {
      schema_ = schema->nodes();
      value out;
      if (!guided(schema->root(), 1, out)) {
        if (path_.segments)
          std::ranges::reverse(*path_.segments);
        return unexpected{failure_};
      }
      if (!input_.empty())
        return unexpected{value_format_error{errc::invalid_argument, length_ - input_.remaining()}};
      return out;
    }
    mp::array_header header;
    std::string_view format;
    std::uint64_t version{};
    if (!take(header) || header.count != 3 || !take(format) || !take(version))
      return unexpected{failure_};
    allow_set_ = version == 2;
    if (format != signature || (!allow_set_ && version != 1))
      return unexpected{value_format_error{errc::unsupported, 0}};
    value out;
    if (!node(1, out))
      return unexpected{failure_};
    if (!input_.empty())
      return unexpected{value_format_error{errc::invalid_argument, length_ - input_.remaining()}};
    return out;
  }

private:
  bool fail(error e) {
    failure_.cause = e;
    return false;
  }
  bool next(mp::logical_token& t) {
    failure_ = {errc::invalid_argument, length_ - input_.remaining()};
    auto item = input_.next();
    if (!item)
      return fail(item.error());
    t = std::move(*item);
    return true;
  }
  template <typename T> bool take(T& out) {
    mp::logical_token item;
    if (!next(item))
      return false;
    if (auto* v = std::get_if<T>(&item)) {
      out = *v;
      return true;
    }
    return false;
  }
  bool count(std::size_t n) {
    return (n <= limits_.max_container_items && n <= limits_.max_nodes) || fail(large());
  }
  bool publish(result<value> result, value& out) {
    if (!result)
      return fail(result.error());
    out = std::move(*result);
    return true;
  }
  struct value_frame {
    detail::value_container data;
    value* output;
    std::size_t remaining;
    bool mapped = false;
  };
  using frames = caors::deque<value_frame>;

  bool composite(std::size_t size, value& out, frames& stack) {
    std::uint64_t id{};
    if (!take(id) || id > static_cast<unsigned>(wrapper::set))
      return false;
    switch (static_cast<wrapper>(id)) {
    case wrapper::record: {
      caors::guid type;
      mp::map_header h;
      if (size != 3 || !take(type) || !take(h) || !count(h.count))
        return false;
      stack.push_back({caors::value_record{type, {}}, &out, h.count});
      return true;
    }
    case wrapper::set: {
      mp::array_header h;
      if (!allow_set_ || size != 2 || !take(h) || !count(h.count))
        return false;
      stack.push_back({caors::value_set{}, &out, h.count});
      return true;
    }
    case wrapper::positional:
    case wrapper::identified: {
      const bool ids = id == static_cast<unsigned>(wrapper::identified);
      mp::array_header h;
      if (size != 2 || !take(h) || !count(h.count))
        return false;
      const auto mode = ids ? caors::sequence_mode::identified : caors::sequence_mode::positional;
      stack.push_back({detail::sequence_draft{mode}, &out, h.count});
      return true;
    }
    case wrapper::global:
    case wrapper::scoped: {
      const bool local = id == static_cast<unsigned>(wrapper::scoped);
      caors::guid domain;
      if (size != (local ? 4u : 3u) || !take(domain))
        return false;
      caors::value_tag tag = caors::global_tag{domain};
      if (local) {
        std::uint64_t number{};
        if (!take(number) || number > UINT32_MAX)
          return false;
        tag = caors::scoped_tag{domain, static_cast<std::uint32_t>(number)};
      }
      stack.push_back({caors::tagged_value{tag, {}}, &out, 1});
      return true;
    }
    }
    return false;
  }
  bool guided_scalar(caors::value_kind k, const mp::logical_token& item, value& out) {
    using enum caors::value_kind;
    if (k == null)
      return std::holds_alternative<std::monostate>(item);
    if (k == boolean) {
      auto* b = std::get_if<bool>(&item);
      if (!b)
        return false;
      out = value{*b};
      return true;
    }
    if (k == binary) {
      auto* b = std::get_if<std::span<const std::byte>>(&item);
      if (!b)
        return false;
      if (b->size() > limits_.max_binary_bytes)
        return fail(large());
      out = value{caors::shared_byte_buffer::copy(*b)};
      return true;
    }
    if (k == guid || k == string) {
      if (k == guid)
        if (auto* id = std::get_if<caors::guid>(&item)) {
          out = value{*id};
          return true;
        }
      auto* s = std::get_if<std::string_view>(&item);
      if (!s)
        return false;
      if (s->size() > limits_.max_string_bytes)
        return fail(large());
      if (k == string)
        out = value::text(*s).value();
      else {
        auto id = caors::guid::parse(*s);
        if (!id)
          return false;
        out = value{*id};
      }
      return true;
    }
    value n;
    if (auto* signed_value = std::get_if<std::int64_t>(&item))
      n = value{*signed_value};
    else if (auto* unsigned_value = std::get_if<std::uint64_t>(&item))
      n = value{*unsigned_value};
    else if (auto* single = std::get_if<float>(&item)) {
      if (k == float32)
        out = value{*single};
      else if (k == float64)
        out = value{static_cast<double>(*single)};
      else
        return false;
      return true;
    } else if (auto* wide = std::get_if<double>(&item)) {
      if (k == float64)
        out = value{*wide};
      else if (k == float32 &&
               (!std::isfinite(*wide) || std::abs(*wide) <= (std::numeric_limits<float>::max)()))
        out = value{static_cast<float>(*wide)};
      else
        return false;
      return true;
    } else
      return false;
    const auto convert = [&]<typename T>() {
      auto num = caors::numeric_cast<T>(n);
      if (!num)
        return fail(std::make_error_code(std::errc::result_out_of_range));
      out = value{*num};
      return true;
    };
    switch (k) {
    case int64:
      return convert.template operator()<std::int64_t>();
    case uint64:
      return convert.template operator()<std::uint64_t>();
    case float32:
      return convert.template operator()<float>();
    case float64:
      return convert.template operator()<double>();
    default:
      return false;
    }
  }
  bool skip_plain(std::size_t depth) {
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit);
    if (!limits_.max_nodes)
      return fail(large());
    --limits_.max_nodes;
    mp::logical_token item;
    if (!next(item))
      return false;
    if (auto* h = std::get_if<mp::array_header>(&item)) {
      if (!count(h->count))
        return false;
      for (std::size_t i = 0; i < h->count; ++i)
        if (!skip_plain(depth + 1))
          return false;
    } else if (auto* m = std::get_if<mp::map_header>(&item)) {
      if (!count(m->count) || m->count > limits_.max_nodes / 2)
        return fail(large());
      for (std::size_t i = 0; i < m->count; ++i)
        if (!skip_plain(depth + 1) || !skip_plain(depth + 1))
          return false;
    } else if (auto* text = std::get_if<std::string_view>(&item);
               text && text->size() > limits_.max_string_bytes)
      return fail(large());
    else if (auto* bytes = std::get_if<std::span<const std::byte>>(&item);
             bytes && bytes->size() > limits_.max_binary_bytes)
      return fail(large());
    return true;
  }
  bool guided(std::size_t index, std::size_t depth, value& out) {
    const auto start = length_ - input_.remaining();
    failure_.offset = start;
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit);
    if (!limits_.max_nodes)
      return fail(large());
    --limits_.max_nodes;
    mp::logical_token item;
    if (!next(item))
      return false;
    const schema_node* shape = &schema_[index];
    if (auto* opt = std::get_if<schema_optional>(shape)) {
      if (std::holds_alternative<std::monostate>(item))
        return true;
      shape = &schema_[opt->element];
    }
    if (auto* opaque = std::get_if<schema_opaque>(shape))
      return (opaque->nullable || !std::holds_alternative<std::monostate>(item)) &&
             logical_content(item, depth, out);
    if (std::holds_alternative<schema_reference>(*shape))
      return guided_scalar(schema_reference::storage, item, out);
    if (auto* scalar = std::get_if<caors::value_kind>(shape))
      return guided_scalar(*scalar, item, out);
    if (auto* e = std::get_if<schema_enum>(shape)) {
      return guided_scalar(caors::value_kind::string, item, out) &&
             (std::ranges::binary_search(e->names, *out.as_string()) ||
              e->aliases.contains(*out.as_string()));
    }
    if (auto* record = std::get_if<schema_record>(shape)) {
      auto* h = std::get_if<mp::map_header>(&item);
      if (!h || !count(h->count))
        return false;
      caors::vector<caors::record_field> fields;
      caors::set<std::string_view> unknown;
      for (std::size_t i = 0; i < h->count; ++i) {
        std::string_view name;
        if (!take(name))
          return false;
        if (name.size() > limits_.max_string_bytes)
          return fail(large());
        auto f = std::ranges::lower_bound(record->fields, name, {}, &schema_field::name);
        if (f == record->fields.end() || f->name != name) {
          if (!limits_.ignore_unknown_fields) {
            fail(errc::invalid_field);
            return path_.field(name);
          }
          if (!unknown.insert(name).second) {
            fail(errc::duplicate_field);
            return path_.field(name);
          }
          if (!skip_plain(depth + 1))
            return path_.field(name);
          continue;
        }
        auto& target = fields.emplace_back();
        target.name = name;
        if (!guided(f->child, depth + 1, target.content))
          return path_.field(name);
      }
      if (!publish(value::record(record->type, fields), out))
        return false;
      for (const auto& f : record->fields)
        if (f.required && !std::ranges::binary_search(out.as_record()->fields, f.name, {},
                                                      &caors::record_field::name)) {
          failure_.offset = start;
          fail(errc::not_found);
          return path_.field(f.name);
        }
      return true;
    }
    if (auto* seq = std::get_if<schema_sequence>(shape)) {
      auto* h = std::get_if<mp::array_header>(&item);
      if (!h || !count(h->count) || (seq->extent && *seq->extent != h->count))
        return false;
      detail::sequence_draft values{seq->mode};
      for (std::size_t i = 0; i < h->count; ++i) {
        caors::guid id{};
        if (seq->mode == caors::sequence_mode::identified) {
          mp::array_header pair;
          if (!take(pair) || pair.count != 2 || !take(id))
            return path_.index(i);
        }
        if (!guided(seq->element, depth + 1, values.append(id)))
          return path_.index(i);
      }
      return publish(values.publish(), out);
    }
    if (auto* set = std::get_if<schema_set>(shape)) {
      auto* h = std::get_if<mp::array_header>(&item);
      if (!h || !count(h->count))
        return false;
      caors::vector<caors::value> elements;
      for (std::size_t i = 0; i < h->count; ++i)
        if (!guided(set->element, depth + 1, elements.emplace_back()))
          return path_.index(i);
      return publish(value::set(elements), out);
    }
    if (auto* map = std::get_if<schema_map>(shape)) {
      auto* h = std::get_if<mp::map_header>(&item);
      if (!h || !count(h->count) || h->count > limits_.max_nodes / 2)
        return false;
      caors::vector<caors::map_entry> entries;
      for (std::size_t i = 0; i < h->count; ++i) {
        auto& e = entries.emplace_back();
        if (!guided(map->key, depth + 1, e.key))
          return path_.entry(i, true);
        if (!guided(map->mapped, depth + 1, e.content))
          return path_.entry(i, false);
      }
      return publish(value::map(entries), out);
    }
    auto* pair = std::get_if<mp::array_header>(&item);
    if (!pair || pair->count != 2)
      return false;
    const auto& cases = std::get<schema_tagged>(*shape).cases;
    caors::value_tag tag;
    if (auto* s = std::get_if<caors::scoped_tag>(&cases.front().tag)) {
      std::uint64_t id{};
      if (!take(id) || id > UINT32_MAX)
        return false;
      tag = caors::scoped_tag{s->domain, static_cast<std::uint32_t>(id)};
    } else {
      caors::guid id;
      if (!take(id))
        return false;
      tag = caors::global_tag{id};
    }
    auto branch = std::ranges::find(cases, tag, &schema_case::tag);
    if (branch == cases.end())
      return false;
    value content;
    if (!guided(branch->child, depth + 1, content))
      return path_.branch(tag);
    return publish(value::tagged(tag, std::move(content)), out);
  }
  bool next_node(std::size_t depth, mp::logical_token& item) {
    failure_.offset = length_ - input_.remaining();
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit);
    if (!limits_.max_nodes)
      return fail(large());
    --limits_.max_nodes;
    return next(item);
  }

  bool node(std::size_t depth, value& out) {
    mp::logical_token item;
    return next_node(depth, item) && logical_content(item, depth, out);
  }

  bool next_child(value_frame& parent, value*& out) {
    if (auto* record = std::get_if<caors::value_record>(&parent.data)) {
      std::string_view name;
      if (!take(name))
        return false;
      if (name.size() > limits_.max_string_bytes)
        return fail(large());
      auto& field = record->fields.emplace_back();
      field.name = name;
      out = &field.content;
    } else if (auto* seq = std::get_if<detail::sequence_draft>(&parent.data)) {
      caors::guid id{};
      if (seq->mode() == caors::sequence_mode::identified) {
        mp::array_header pair;
        if (!take(pair) || pair.count != 2 || !take(id))
          return false;
      }
      out = &seq->append(id);
    } else if (auto* set = std::get_if<caors::value_set>(&parent.data)) {
      out = &set->elements.emplace_back();
    } else if (auto* map = std::get_if<caors::value_map>(&parent.data)) {
      if (!parent.mapped) {
        out = &map->entries.emplace_back().key;
        parent.mapped = true;
        return true;
      }
      if (!map->entries.back().key.is_map_key())
        return false;
      parent.mapped = false;
      out = &map->entries.back().content;
    } else {
      out = &std::get<caors::tagged_value>(parent.data).content;
    }
    --parent.remaining;
    return true;
  }

  bool logical_content(const mp::logical_token& item, std::size_t depth, value& out) {
    // 父帧在子节点完成前保持地址稳定，避免递归消耗 Web 宿主的调用栈。
    frames stack;
    if (!open_node(item, out, stack))
      return false;
    while (!stack.empty()) {
      auto& parent = stack.back();
      if (!parent.remaining) {
        if (!publish(detail::finish_container(parent.data), *parent.output))
          return false;
        stack.pop_back();
        continue;
      }
      value* child = nullptr;
      mp::logical_token token;
      if (!next_child(parent, child) || !child || !next_node(depth + stack.size(), token) ||
          !open_node(token, *child, stack))
        return false;
    }
    return true;
  }

  bool open_node(const mp::logical_token& item, value& out, frames& stack) {
    return std::visit(
        [&](auto v) -> bool {
          using T = decltype(v);
          if constexpr (std::same_as<T, mp::array_header>)
            return composite(v.count, out, stack);
          else if constexpr (std::same_as<T, mp::map_header>) {
            if (!count(v.count) || v.count > limits_.max_nodes / 2)
              return fail(large());
            stack.push_back({caors::value_map{}, &out, v.count});
            return true;
          } else {
            if constexpr (std::same_as<T, std::span<const std::byte>>) {
              if (v.size() > limits_.max_binary_bytes)
                return fail(large());
              out = value{caors::shared_byte_buffer::copy(v)};
            } else if constexpr (std::same_as<T, std::string_view>) {
              if (v.size() > limits_.max_string_bytes)
                return fail(large());
              out = value::text(v).value();
            } else if constexpr (!std::same_as<T, std::monostate>)
              out = value{v};
            return true;
          }
        },
        item);
  }
  bool allow_set_ = true;
  mp::basic_cursor<true> input_;
  std::size_t length_;
  std::span<const schema_node> schema_;
  value_format_limits limits_;
  detail::decode_path path_;
  value_format_error failure_{errc::invalid_argument, 0};
};
} // namespace
result<shared_byte_buffer> canonical::encode(const value& input, value_format_limits limits) {
  return encoder{limits, true}.run(input);
}
result<caors::shared_byte_buffer> messagepack::encode(const value& v, value_format_limits limits) {
  return encoder{limits}.run(v);
}
result<value, value_format_error> messagepack::decode(std::span<const std::byte> b,
                                                      value_format_limits limits) {
  return decoder{b, limits}.run();
}
result<caors::shared_byte_buffer> messagepack::encode(const data_schema& schema, const value& v,
                                                     value_format_limits limits) {
  return encoder{limits}.run(v, &schema);
}
result<value, value_format_error> messagepack::decode(const data_schema& schema,
                                                      std::span<const std::byte> bytes,
                                                      value_format_limits limits) {
  return decoder{bytes, limits}.run(&schema);
}
result<caors::value, value_format_error> detail::decode_document(const data_schema& schema,
                                                                std::span<const std::byte> bytes,
                                                                value_format_limits limits,
                                                                decode_path path) {
  return decoder{bytes, limits, path}.run(&schema);
}
} // namespace caors::serialization
