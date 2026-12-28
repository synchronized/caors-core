// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../detail/guided_decode.h"
#include "../detail/value_container.h"
#include "../yaml/syntax.h"
#include "caors/containers/deque.h"
#include "caors/containers/map.h"
#include "caors/containers/set.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/yaml.h"
#include "json_cursor.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>

namespace caors::serialization {
namespace {

struct token {
  std::string_view raw;
  std::size_t next;
};

class decoder {
public:
  decoder(std::string_view input, value_format_limits limits, detail::decode_path path = {})
      : input_(input), cursor_(input, 0, input.size()), limits_(limits), path_(path) {}

  result<caors::value, value_format_error> decode(const data_schema* schema = nullptr,
                                                  yaml::detail::node* tree = nullptr,
                                                  yaml::detail::bindings* keys = nullptr) {
    keys_ = keys;
    if (limits_.max_depth > 256)
      return unexpected{value_format_error{errc::invalid_argument, 0}};
    if (input_.size() > limits_.max_bytes || !limits_.max_nodes)
      return unexpected{value_format_error{too_large(), 0}};
    caors::vector<frame> stack;
    // 两种语法共享逻辑解码，YAML 的标量和源位置借用本次调用内的语法树。
    if (tree) {
      auto budget = yaml::detail::syntax_limits(limits_, input_.size());
      auto parsed = yaml::detail::parser(input_, budget).read();
      if (!parsed)
        return unexpected{parsed.error()};
      *tree = std::move(*parsed);
      index_yaml(*tree);
    } else if (!index_document(stack)) {
      if (schema && path_.segments)
        syntax_path(*schema, stack);
      return unexpected{error_};
    }
    if (schema) {
      schema_ = schema->nodes();
      caors::value out;
      if (!guided(0, schema->root(), 1, out)) {
        if (path_.segments)
          std::ranges::reverse(*path_.segments);
        return unexpected{error_};
      }
      return out;
    }
    envelope doc;
    if (!members(0, doc) || !shape(0, doc, {"$format", "$version", "$value"}))
      return unexpected{error_};
    caors::string format;
    if (!string_at(doc.at("$format"), format))
      return unexpected{error_};
    allow_set_ = raw(doc.at("$version")) == "2";
    if (format != "caors.value" || (!allow_set_ && raw(doc.at("$version")) != "1"))
      return unexpected{value_format_error{
          errc::unsupported,
          offset(format != "caors.value" ? doc.at("$format") : doc.at("$version"))}};
    caors::value value;
    if (!node(doc.at("$value"), 1, value))
      return unexpected{error_};
    return value;
  }

private:
  struct frame {
    std::size_t first;
    char close;
    std::size_t child = 0; // 数组元素下标或已读字段名的 token 下标
    bool reading_value = false;
  };
  using envelope = caors::map<caors::string, std::size_t, std::less<>>;
  static error too_large() { return std::make_error_code(std::errc::value_too_large); }
  bool fail_at(std::size_t position, error cause = errc::invalid_argument) {
    error_ = {cause, position};
    return false;
  }
  bool fail(std::size_t i, error cause = errc::invalid_argument) {
    return fail_at(offset(i), cause);
  }
  std::string_view raw(std::size_t i) const { return tokens_[i].raw; }
  std::size_t offset(std::size_t i) const {
    if (!yaml_nodes_.empty())
      return yaml_nodes_[i]->offset;
    return static_cast<std::size_t>(raw(i).data() - input_.data());
  }

  void index_yaml(const yaml::detail::node& v) {
    using enum yaml::detail::style;
    std::string_view raw_text;
    switch (v.form) {
    case mapping:
      raw_text = "{";
      break;
    case sequence:
      raw_text = "[";
      break;
    case plain:
      raw_text = v.text;
      break;
    case quoted:
    case literal:
      raw_text = "\"";
      break;
    }
    const auto index = tokens_.size();
    yaml_nodes_.push_back(&v);
    tokens_.push_back({raw_text, 0});
    for (const auto& child : v.children)
      index_yaml(child);
    tokens_[index].next = tokens_.size();
  }

  bool add_token(std::size_t start) {
    // 一个逻辑节点最多包含标签、序列身份或映射对的固定数量包装。
    if (tokens_.size() > 12 && (tokens_.size() - 12) / 16 >= limits_.max_nodes)
      return fail_at(start, too_large());
    tokens_.push_back({input_.substr(start, cursor_.position() - start), tokens_.size() + 1});
    return true;
  }

  bool string_token() {
    const auto start = cursor_.position();
    if (auto e = cursor_.parse_string(scratch_); e.failed())
      return fail_at(start, e);
    return add_token(start);
  }

  bool key(frame& parent) {
    parent.child = tokens_.size();
    if (!string_token())
      return false;
    cursor_.skip_space();
    parent.reading_value = true;
    if (!cursor_.consume(':'))
      return fail_at(cursor_.position());
    cursor_.skip_space();
    return true;
  }

  // 一次扫描建立子树终点索引。即使 $kind 在载荷后，也不必反复扫描整个子树。
  bool index_document(caors::vector<frame>& stack) {
    cursor_.skip_space();
    for (;;) {
      const auto start = cursor_.position();
      const char c = cursor_.peek();
      if (c == '{' || c == '[') {
        if (stack.size() >= 3 * limits_.max_depth + 3)
          return fail_at(start, errc::recursion_limit);
        (void)cursor_.consume(c);
        const auto first = tokens_.size();
        if (!add_token(start))
          return false;
        const char close = c == '{' ? '}' : ']';
        cursor_.skip_space();
        if (!cursor_.consume(close)) {
          stack.push_back({first, close, 0, c == '['});
          if (c == '{' && !key(stack.back()))
            return false;
          continue;
        }
      } else if (c == '"') {
        if (!string_token())
          return false;
      } else {
        if (c == '-' || (c >= '0' && c <= '9')) {
          if (auto e = cursor_.skip_number(); e.failed())
            return fail_at(start, e);
        } else if (!(cursor_.consume_text("true") || cursor_.consume_text("false") ||
                     cursor_.consume_text("null")))
          return fail_at(start);
        if (!add_token(start))
          return false;
      }
      for (;;) {
        cursor_.skip_space();
        if (stack.empty())
          return cursor_.eof() || fail_at(cursor_.position());
        auto& parent = stack.back();
        parent.reading_value = false;
        if (cursor_.consume(parent.close)) {
          tokens_[parent.first].next = tokens_.size();
          stack.pop_back();
          continue;
        }
        if (!cursor_.consume(','))
          return fail_at(cursor_.position());
        cursor_.skip_space();
        if (parent.close == '}') {
          if (!key(parent))
            return false;
        } else {
          ++parent.child;
          parent.reading_value = true;
        }
        break;
      }
    }
  }

  // 语法扫描先于契约解码。只报告已经识别出的逻辑位置，避免将格式包装字段当作业务字段。
  void syntax_path(const data_schema& schema, const caors::vector<frame>& stack) {
    const auto nodes = schema.nodes();
    auto index = schema.root();
    for (const auto& parent : stack) {
      if (!parent.reading_value)
        break;
      if (auto* opt = std::get_if<schema_optional>(&nodes[index]))
        index = opt->element;
      if (const auto* record = std::get_if<schema_record>(&nodes[index]);
          record && parent.close == '}') {
        const auto text = raw(parent.child);
        detail::json_cursor cursor{text, 0, text.size()};
        caors::string name;
        if (cursor.parse_string(name).failed() || name.size() > limits_.max_string_bytes)
          break;
        path_.field(name);
        const auto field = std::ranges::lower_bound(record->fields, name, {}, &schema_field::name);
        if (field == record->fields.end() || field->name != name)
          break;
        index = field->child;
      } else if (const auto* seq = std::get_if<schema_sequence>(&nodes[index]);
                 seq && parent.close == ']') {
        path_.index(parent.child);
        if (seq->mode == caors::sequence_mode::identified)
          break;
        index = seq->element;
      } else {
        break;
      }
    }
  }

  bool string_at(std::size_t i, caors::string& out) {
    if (!yaml_nodes_.empty()) {
      const auto& v = *yaml_nodes_[i];
      if (v.form == yaml::detail::style::mapping || v.form == yaml::detail::style::sequence)
        return fail(i);
      out = v.text;
      return true;
    }
    detail::json_cursor cursor{raw(i), 0, raw(i).size()};
    if (auto e = cursor.parse_string(out); e.failed())
      return fail(i, e);
    return true;
  }

  bool members(std::size_t i, envelope& out) {
    if (raw(i) != "{")
      return fail(i);
    for (auto k = i + 1; k < tokens_[i].next; k = tokens_[k + 1].next) {
      caors::string name;
      if (!string_at(k, name))
        return false;
      if (out.size() >= 4 || !out.emplace(std::move(name), k + 1).second)
        return fail(k);
    }
    return true;
  }

  bool shape(std::size_t i, const envelope& env, std::initializer_list<std::string_view> keys) {
    if (env.size() != keys.size())
      return fail(i);
    for (auto key : keys)
      if (!env.contains(key))
        return fail(i);
    return true;
  }

  bool uuid(std::size_t i, caors::guid& id) {
    caors::string text;
    if (!string_at(i, text))
      return false;
    auto parsed = caors::guid::parse(text);
    if (!parsed)
      return fail(i);
    id = *parsed;
    return true;
  }

  template <typename T> bool numeric(std::size_t i, std::string_view text, T& output) {
    if (!yaml_nodes_.empty()) {
      detail::json_cursor number{text, 0, text.size()};
      if (number.skip_number().failed() || !number.eof())
        return fail(i);
    }
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), output);
    return (ec == std::errc{} && end == text.data() + text.size()) || fail(i);
  }

  template <typename T> bool integer(std::size_t i, caors::value& result, bool object_key = false) {
    caors::string text;
    if (!string_at(i, text))
      return false;
    if (object_key && text.size() > limits_.max_string_bytes)
      return fail(i, too_large());
    if (object_key && text == "-0")
      return fail(i);
    std::string_view digits{text};
    if (digits.starts_with('-'))
      digits.remove_prefix(1);
    if (digits.empty() || (digits.size() > 1 && digits.front() == '0'))
      return fail(i);
    T n{};
    if (!numeric(i, text, n))
      return false;
    result = caors::value{n};
    return true;
  }

  template <typename T> bool floating(std::size_t i, caors::value& result) {
    T n{};
    if (raw(i).starts_with('"')) {
      caors::string text;
      if (!string_at(i, text))
        return false;
      if (text == "nan")
        n = std::numeric_limits<T>::quiet_NaN();
      else if (text == "+inf")
        n = std::numeric_limits<T>::infinity();
      else if (text == "-inf")
        n = -std::numeric_limits<T>::infinity();
      else
        return fail(i);
    } else if (!numeric(i, raw(i), n) || !std::isfinite(n)) {
      return fail(i);
    }
    result = caors::value{n};
    return true;
  }

  bool binary(std::size_t i, caors::value& result) {
    caors::string text;
    if (!string_at(i, text))
      return false;
    if (text.size() % 4 != 0)
      return fail(i);
    const auto padding = text.ends_with("==") ? 2U : text.ends_with('=') ? 1U : 0U;
    const auto bytes = text.size() / 4 * 3 - padding;
    if (bytes > limits_.max_binary_bytes)
      return fail(i, too_large());
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    caors::byte_buffer buffer;
    buffer.reserve(bytes);
    unsigned bits = 0, count = 0;
    for (std::size_t j = 0; j < text.size() - padding; ++j) {
      const auto digit = alphabet.find(text[j]);
      if (digit == std::string_view::npos)
        return fail(i);
      bits = (bits << 6) | static_cast<unsigned>(digit);
      count += 6;
      if (count >= 8) {
        count -= 8;
        buffer.push_back(static_cast<std::byte>((bits >> count) & 0xffU));
      }
    }
    if ((bits & ((1U << count) - 1U)) != 0 || buffer.size() != bytes)
      return fail(i);
    auto frozen = std::move(buffer).freeze();
    if (!frozen)
      return fail(i, frozen.error());
    result = caors::value{std::move(*frozen)};
    return true;
  }

  bool publish(std::size_t i, result<caors::value> value, caors::value& out) {
    if (!value)
      return fail(i, value.error());
    out = std::move(*value);
    return true;
  }

  // 每个复合节点在堆上保留一个构造帧，子节点完成后才发布父节点。
  struct value_frame {
    detail::value_container data;
    caors::value* output;
    std::size_t origin;
    std::size_t next;
    std::size_t end;
    std::optional<std::size_t> mapped;
  };
  using frames = caors::deque<value_frame>;

  bool open_node(std::size_t i, caors::value& out, frames& stack) {
    if (nodes_++ == limits_.max_nodes)
      return fail(i, too_large());
    envelope env;
    if (!members(i, env))
      return false;
    if (!env.contains("$kind"))
      return fail(i);
    caors::string kind;
    if (!string_at(env.at("$kind"), kind))
      return false;
    if (kind == "null")
      return shape(i, env, {"$kind"});
    if (kind == "tagged") {
      caors::value_tag tag;
      caors::guid id;
      if (env.contains("$type")) {
        if (!shape(i, env, {"$kind", "$type", "$value"}) || !uuid(env.at("$type"), id))
          return false;
        tag = caors::global_tag{id};
      } else {
        if (!shape(i, env, {"$kind", "$domain", "$case", "$value"}) || !uuid(env.at("$domain"), id))
          return false;
        std::uint32_t number{};
        if (!numeric(env.at("$case"), raw(env.at("$case")), number))
          return false;
        tag = caors::scoped_tag{id, number};
      }
      const auto child = env.at("$value");
      stack.push_back({caors::tagged_value{tag, {}}, &out, i, child, tokens_[child].next, {}});
      return true;
    }
    if (kind == "record") {
      const bool typed = env.contains("$type");
      if (!(typed ? shape(i, env, {"$kind", "$type", "$value"})
                  : shape(i, env, {"$kind", "$value"})))
        return false;
      caors::guid type;
      if (typed && (!uuid(env.at("$type"), type) || !type))
        return fail(env.at("$type"));
      const auto v = env.at("$value");
      if (raw(v) != "{")
        return fail(v);
      stack.push_back({caors::value_record{type, {}}, &out, v, v + 1, tokens_[v].next, {}});
      return true;
    }
    if (kind == "sequence") {
      if (!shape(i, env, {"$kind", "$mode", "$value"}))
        return false;
      caors::string mode;
      if (!string_at(env.at("$mode"), mode))
        return false;
      if (mode != "identified" && mode != "positional")
        return fail(env.at("$mode"));
      const auto v = env.at("$value");
      if (raw(v) != "[")
        return fail(v);
      const auto order = mode == "identified" ? caors::sequence_mode::identified
                                              : caors::sequence_mode::positional;
      stack.push_back({detail::sequence_draft{order}, &out, v, v + 1, tokens_[v].next, {}});
      return true;
    }
    if (kind == "map" || (kind == "set" && allow_set_)) {
      if (!shape(i, env, {"$kind", "$value"}))
        return false;
      const auto v = env.at("$value");
      if (raw(v) != "[")
        return fail(v);
      if (kind == "set")
        stack.push_back({caors::value_set{}, &out, v, v + 1, tokens_[v].next, {}});
      else
        stack.push_back({caors::value_map{}, &out, v, v + 1, tokens_[v].next, {}});
      return true;
    }
    if (!shape(i, env, {"$kind", "$value"}))
      return false;
    const auto v = env.at("$value");
    if (kind == "bool") {
      if (raw(v) != "true" && raw(v) != "false")
        return fail(v);
      out = caors::value{raw(v) == "true"};
    } else if (kind == "i64")
      return integer<std::int64_t>(v, out);
    else if (kind == "u64")
      return integer<std::uint64_t>(v, out);
    else if (kind == "f32")
      return floating<float>(v, out);
    else if (kind == "f64")
      return floating<double>(v, out);
    else if (kind == "guid") {
      caors::guid id;
      if (!uuid(v, id))
        return false;
      out = caors::value{id};
    } else if (kind == "string") {
      caors::string text;
      if (!string_at(v, text))
        return false;
      if (text.size() > limits_.max_string_bytes)
        return fail(v, too_large());
      out = caors::value::text(text).value();
    } else if (kind == "binary")
      return binary(v, out);
    else
      return fail(env.at("$kind"), errc::unsupported);
    return true;
  }

  bool next_child(value_frame& parent, std::size_t& child, caors::value*& output) {
    const auto k = parent.next;
    if (auto* record = std::get_if<caors::value_record>(&parent.data)) {
      if (record->fields.size() >= limits_.max_container_items)
        return fail(k, too_large());
      auto& field = record->fields.emplace_back();
      if (!string_at(k, field.name))
        return false;
      if (field.name.size() > limits_.max_string_bytes)
        return fail(k, too_large());
      child = k + 1;
      parent.next = tokens_[child].next;
      output = &field.content;
    } else if (auto* seq = std::get_if<detail::sequence_draft>(&parent.data)) {
      if (seq->size() >= limits_.max_container_items)
        return fail(k, too_large());
      caors::guid id{};
      child = k;
      if (seq->mode() == caors::sequence_mode::identified) {
        envelope entry;
        if (!members(k, entry) || !shape(k, entry, {"$id", "$value"}) ||
            !uuid(entry.at("$id"), id))
          return false;
        child = entry.at("$value");
      }
      parent.next = tokens_[k].next;
      output = &seq->append(id);
    } else if (auto* set = std::get_if<caors::value_set>(&parent.data)) {
      if (set->elements.size() >= limits_.max_container_items)
        return fail(k, too_large());
      child = k;
      parent.next = tokens_[k].next;
      output = &set->elements.emplace_back();
    } else if (auto* map = std::get_if<caors::value_map>(&parent.data)) {
      if (parent.mapped) {
        child = *parent.mapped;
        parent.mapped.reset();
        output = &map->entries.back().content;
      } else {
        if (map->entries.size() >= limits_.max_container_items)
          return fail(k, too_large());
        child = k + 1;
        if (raw(k) != "[" || child >= tokens_[k].next)
          return fail(k);
        const auto mapped = tokens_[child].next;
        if (mapped >= tokens_[k].next || tokens_[mapped].next != tokens_[k].next)
          return fail(k);
        parent.mapped = mapped;
        parent.next = tokens_[k].next;
        output = &map->entries.emplace_back().key;
      }
    } else {
      child = k;
      parent.next = parent.end;
      output = &std::get<caors::tagged_value>(parent.data).content;
    }
    return true;
  }

  bool node(std::size_t i, std::size_t depth, caors::value& out) {
    if (depth > limits_.max_depth)
      return fail(i, errc::recursion_limit);
    frames stack;
    if (!open_node(i, out, stack))
      return false;
    while (!stack.empty()) {
      auto& parent = stack.back();
      if (parent.next == parent.end && !parent.mapped) {
        if (!publish(parent.origin, detail::finish_container(parent.data), *parent.output))
          return false;
        stack.pop_back();
        continue;
      }
      std::size_t child = parent.next;
      caors::value* output = nullptr;
      if (!next_child(parent, child, output))
        return false;
      if (!output)
        return fail(child);
      if (stack.size() > limits_.max_depth - depth)
        return fail(child, errc::recursion_limit);
      if (!open_node(child, *output, stack))
        return false;
    }
    return true;
  }

  bool guided_scalar(std::size_t i, caors::value_kind k, caors::value& out) {
    using enum caors::value_kind;
    switch (k) {
    case null:
      return raw(i) == "null" || fail(i);
    case boolean:
      if (raw(i) != "true" && raw(i) != "false")
        return fail(i);
      out = caors::value{raw(i) == "true"};
      return true;
    case int64: {
      std::int64_t n{};
      if (!numeric(i, raw(i), n))
        return false;
      out = caors::value{n};
      return true;
    }
    case uint64: {
      std::uint64_t n{};
      if (!numeric(i, raw(i), n))
        return false;
      out = caors::value{n};
      return true;
    }
    case float32:
      return !raw(i).starts_with('"') ? floating<float>(i, out) : fail(i);
    case float64:
      return !raw(i).starts_with('"') ? floating<double>(i, out) : fail(i);
    case guid: {
      caors::guid id;
      if (!uuid(i, id))
        return false;
      out = caors::value{id};
      return true;
    }
    case string: {
      caors::string text;
      if (!string_at(i, text))
        return false;
      if (text.size() > limits_.max_string_bytes)
        return fail(i, too_large());
      out = caors::value::text(text).value();
      return true;
    }
    case binary:
      return this->binary(i, out);
    default:
      return fail(i, errc::unsupported);
    }
  }

  bool skip_plain(std::size_t i, std::size_t depth) {
    if (depth > limits_.max_depth)
      return fail(i, errc::recursion_limit);
    if (nodes_++ == limits_.max_nodes)
      return fail(i, too_large());
    const bool object = raw(i) == "{";
    if (!object && raw(i) != "[") {
      if (raw(i).starts_with('"')) {
        if (!string_at(i, scratch_))
          return false;
        if (scratch_.size() > limits_.max_string_bytes)
          return fail(i, too_large());
      }
      return true;
    }
    caors::set<caors::string> keys;
    std::size_t count = 0;
    for (auto k = i + 1; k < tokens_[i].next;) {
      if (count++ >= limits_.max_container_items)
        return fail(k, too_large());
      if (object) {
        caors::string name;
        if (!string_at(k, name))
          return false;
        if (name.size() > limits_.max_string_bytes)
          return fail(k, too_large());
        if (!keys.insert(std::move(name)).second)
          return fail(k, errc::duplicate_field);
        ++k;
      }
      if (!skip_plain(k, depth + 1))
        return false;
      k = tokens_[k].next;
    }
    return true;
  }

  bool guided_record(std::size_t i, const schema_record& schema, std::size_t depth,
                     caors::value& out) {
    if (raw(i) != "{")
      return fail(i);
    caors::vector<caors::record_field> fields;
    caors::set<caors::string> unknown;
    for (auto k = i + 1; k < tokens_[i].next; k = tokens_[k + 1].next) {
      if (fields.size() + unknown.size() >= limits_.max_container_items)
        return fail(k, too_large());
      caors::string name;
      if (!string_at(k, name))
        return false;
      if (name.size() > limits_.max_string_bytes)
        return fail(k, too_large());
      auto it = std::ranges::lower_bound(schema.fields, name, {}, &schema_field::name);
      if (it == schema.fields.end() || it->name != name) {
        if (!limits_.ignore_unknown_fields) {
          fail(k, errc::invalid_field);
          return path_.field(name);
        }
        auto [field, inserted] = unknown.insert(std::move(name));
        if (!inserted) {
          fail(k, errc::duplicate_field);
          return path_.field(*field);
        }
        if (!skip_plain(k + 1, depth + 1))
          return path_.field(*field);
        continue;
      }
      auto& f = fields.emplace_back();
      f.name = std::move(name);
      if (!guided(k + 1, it->child, depth + 1, f.content))
        return path_.field(f.name);
    }
    if (!publish(i, caors::value::record(schema.type, fields), out))
      return false;
    const auto& actual = out.as_record()->fields;
    for (const auto& f : schema.fields)
      if (f.required &&
          !std::ranges::binary_search(actual, f.name, {}, &caors::record_field::name)) {
        fail(i, errc::not_found);
        return path_.field(f.name);
      }
    return true;
  }

  bool guided_sequence(std::size_t i, const schema_sequence& schema, std::size_t depth,
                       caors::value& out) {
    if (raw(i) != "[")
      return fail(i);
    detail::sequence_draft elements{schema.mode};
    for (auto k = i + 1; k < tokens_[i].next; k = tokens_[k].next) {
      if (elements.size() >= limits_.max_container_items)
        return fail(k, too_large());
      caors::guid id{};
      auto v = k;
      if (schema.mode == caors::sequence_mode::identified) {
        envelope env;
        if (!members(k, env) || !shape(k, env, {"$id", "$value"}) ||
            !uuid(env.at("$id"), id))
          return path_.index(elements.size());
        v = env.at("$value");
        if (keys_)
          keys_->emplace(offset(k), identity_step{id});
      }
      if (!guided(v, schema.element, depth + 1, elements.append(id)))
        return path_.index(elements.size() - 1);
    }
    if (schema.extent && elements.size() != *schema.extent)
      return fail(i, errc::invalid_type);
    return publish(i, elements.publish(), out);
  }

  bool guided_map(std::size_t i, const schema_map& schema, std::size_t depth, caors::value& out) {
    const auto& key_schema = schema_[schema.key];
    const auto* scalar = std::get_if<caors::value_kind>(&key_schema);
    // 旧格式仅对整数和 GUID 键使用二元数组。
    const bool object = raw(i) == "{";
    const bool legacy =
        scalar && (*scalar == caors::value_kind::int64 || *scalar == caors::value_kind::uint64 ||
                   *scalar == caors::value_kind::guid);
    if (!object && (raw(i) != "[" || !legacy))
      return fail(i);
    caors::vector<caors::map_entry> entries;
    for (auto k = i + 1; k < tokens_[i].next;) {
      if (entries.size() >= limits_.max_container_items)
        return fail(k, too_large());
      const auto key = object ? k : k + 1;
      if (!object && (raw(k) != "[" || key >= tokens_[k].next))
        return fail(k);
      const auto v = tokens_[key].next;
      if (!object && (v >= tokens_[k].next || tokens_[v].next != tokens_[k].next))
        return fail(k);
      auto& e = entries.emplace_back();
      if (!guided(key, schema.key, depth + 1, e.key, object))
        return path_.entry(entries.size() - 1, true);
      if (keys_ && object)
        keys_->emplace(offset(v), key_step{e.key});
      if (!guided(v, schema.mapped, depth + 1, e.content))
        return path_.entry(entries.size() - 1, false);
      k = tokens_[v].next;
    }
    return publish(i, caors::value::map(entries), out);
  }
  bool guided(std::size_t i, std::size_t index, std::size_t depth, caors::value& out,
              bool object_key = false) {
    if (depth > limits_.max_depth)
      return fail(i, errc::recursion_limit);
    const schema_node* shape_node = &schema_[index];
    if (auto* opt = std::get_if<schema_optional>(shape_node); opt && raw(i) != "null")
      shape_node = &schema_[opt->element];
    if (auto* opaque = std::get_if<schema_opaque>(shape_node)) {
      if (!node(i, depth, out))
        return false;
      return opaque->nullable || out.kind() != caors::value_kind::null ||
             fail(i, errc::invalid_type);
    }
    if (nodes_++ == limits_.max_nodes)
      return fail(i, too_large());
    if (std::holds_alternative<schema_optional>(*shape_node))
      return true;
    constexpr auto guid_kind = caors::value_kind::guid;
    if (auto* k = std::holds_alternative<schema_reference>(*shape_node)
                      ? &guid_kind
                      : std::get_if<caors::value_kind>(shape_node)) {
      if (object_key && *k == caors::value_kind::guid &&
          limits_.max_string_bytes < caors::guid::text_size)
        return fail(i, too_large());
      if (object_key && *k == caors::value_kind::int64)
        return integer<std::int64_t>(i, out, true);
      if (object_key && *k == caors::value_kind::uint64)
        return integer<std::uint64_t>(i, out, true);
      return guided_scalar(i, *k, out);
    }
    if (auto* r = std::get_if<schema_record>(shape_node))
      return guided_record(i, *r, depth, out);
    if (auto* s = std::get_if<schema_sequence>(shape_node))
      return guided_sequence(i, *s, depth, out);
    if (auto* set = std::get_if<schema_set>(shape_node)) {
      if (raw(i) != "[")
        return fail(i);
      caors::vector<caors::value> elements;
      for (auto k = i + 1; k < tokens_[i].next; k = tokens_[k].next) {
        if (elements.size() >= limits_.max_container_items)
          return fail(k, too_large());
        if (!guided(k, set->element, depth + 1, elements.emplace_back()))
          return path_.index(elements.size() - 1);
        if (keys_)
          keys_->emplace(offset(k), key_step{elements.back()});
      }
      return publish(i, caors::value::set(elements), out);
    }
    if (auto* m = std::get_if<schema_map>(shape_node))
      return guided_map(i, *m, depth, out);
    if (auto* e = std::get_if<schema_enum>(shape_node)) {
      if (!guided_scalar(i, caors::value_kind::string, out))
        return false;
      return std::ranges::binary_search(e->names, *out.as_string()) ||
             e->aliases.contains(*out.as_string()) || fail(i, errc::invalid_type);
    }
    const auto& cases = std::get<schema_tagged>(*shape_node).cases;
    envelope env;
    if (!members(i, env))
      return false;
    caors::value_tag tag;
    if (std::holds_alternative<caors::global_tag>(cases.front().tag)) {
      caors::guid id;
      if (!shape(i, env, {"$type", "$value"}) || !uuid(env.at("$type"), id))
        return false;
      tag = caors::global_tag{id};
    } else {
      std::uint32_t id{};
      if (!shape(i, env, {"$case", "$value"}) ||
          !numeric(env.at("$case"), raw(env.at("$case")), id))
        return false;
      tag = caors::scoped_tag{std::get<caors::scoped_tag>(cases.front().tag).domain, id};
    }
    auto it = std::ranges::find(cases, tag, &schema_case::tag);
    if (it == cases.end())
      return fail(i, errc::invalid_type);
    caors::value child;
    if (!guided(env.at("$value"), it->child, depth + 1, child))
      return path_.branch(tag);
    return publish(i, caors::value::tagged(tag, std::move(child)), out);
  }
  bool allow_set_ = true;
  std::span<const schema_node> schema_;
  std::string_view input_;
  detail::json_cursor cursor_;
  value_format_limits limits_;
  detail::decode_path path_;
  caors::vector<token> tokens_;
  yaml::detail::bindings* keys_ = nullptr;
  caors::vector<const yaml::detail::node*> yaml_nodes_;
  caors::string scratch_;
  std::size_t nodes_ = 0;
  value_format_error error_{};
};
} // namespace

result<caors::value, value_format_error> json::decode(std::string_view text,
                                                      value_format_limits limits) {
  return decoder{text, limits}.decode();
}
result<caors::value, value_format_error>
json::decode(const data_schema& schema, std::string_view text, value_format_limits limits) {
  return decoder{text, limits}.decode(&schema);
}
result<caors::value, value_format_error> detail::decode_document(const data_schema& schema,
                                                                 std::string_view text,
                                                                 value_format_limits limits,
                                                                 decode_path path) {
  return decoder{text, limits, path}.decode(&schema);
}
result<caors::value, value_format_error> yaml::decode(std::string_view text,
                                                      value_format_limits limits) {
  yaml::detail::node tree;
  return decoder{text, limits}.decode(nullptr, &tree);
}
result<caors::value, value_format_error>
yaml::decode(const data_schema& schema, std::string_view text, value_format_limits limits) {
  yaml::detail::node tree;
  return yaml::detail::decode_tree(schema, text, limits, tree);
}
result<caors::value, value_format_error>
yaml::detail::decode_tree(const data_schema& schema, std::string_view text,
                          value_format_limits limits, yaml::detail::node& tree,
                          serialization::detail::decode_path path, yaml::detail::bindings* keys) {
  return decoder{text, limits, path}.decode(&schema, &tree, keys);
}
} // namespace caors::serialization
