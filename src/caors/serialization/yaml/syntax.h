// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "../detail/guided_decode.h"
#include "../json/json_cursor.h"
#include "../json/json_string.h"
#include "caors/containers/set.h"
#include "caors/serialization/value_format.h"
#include <algorithm>
#include <limits>

namespace caors::serialization::yaml::detail {
// 标量由上层契约解释，映射按键值交替存储。偏移相对于原始 UTF-8 输入。
enum class style { plain, quoted, literal, mapping, sequence };
struct node {
  style form = style::plain;
  std::size_t offset = 0;
  caors::string text;
  caors::vector<node> children;
  caors::vector<caors::string> before;
  caors::string side;
  // 集合末尾的独立注释属于集合本身。
  caors::vector<caors::string> trailing;
};
inline value_format_limits syntax_limits(value_format_limits limits_, std::size_t bytes) {
  auto budget = limits_;
  // 自描述标签、标识序列和映射包装不消耗逻辑预算。
  budget.max_nodes = std::min(
      bytes,
      std::min(limits_.max_nodes, (std::numeric_limits<std::size_t>::max() - 12) / 16) * 16 + 12);
  budget.max_depth = std::min<std::size_t>(256, 3 * limits_.max_depth + 3);
  budget.max_container_items = std::max<std::size_t>(4, limits_.max_container_items);
  budget.max_string_bytes = bytes;
  return budget;
}
// 仅文档模式记录源偏移到逻辑步骤的映射，避免按排序后的下标猜测输入顺序。
using bindings = caors::map<std::size_t, value_step>;
result<caors::value, value_format_error>
decode_tree(const data_schema& schema, std::string_view text, value_format_limits limits,
            node& tree, serialization::detail::decode_path path = {}, bindings* keys = nullptr);

class parser {
  using view = std::string_view;
  using size = std::size_t;
  using names = caors::set<caors::string>;
  view src;
  value_format_limits limits;
  size pos = 0, end = 0, count = 0;
  value_format_error problem{errc::invalid_argument, 0};
  bool fail(errc code = errc::invalid_argument) {
    problem = {code, pos};
    return false;
  }
  char peek() const { return pos < end ? src[pos] : '\0'; }
  bool take(char c) {
    if (peek() != c)
      return false;
    ++pos;
    return true;
  }
  void spaces() {
    while (take(' ')) {
    }
  }
  void line() {
    end = src.find('\n', pos);
    if (end == view::npos)
      end = src.size();
    else if (end > pos && src[end - 1] == '\r')
      --end;
  }
  void next() {
    pos = end;
    if (pos < src.size() && src[pos] == '\r')
      ++pos;
    if (pos < src.size())
      ++pos;
    line();
  }
  bool enter(node& v, size depth) {
    if (depth > limits.max_depth)
      return fail(errc::recursion_limit);
    if (++count > limits.max_nodes)
      return fail();
    v.offset = pos;
    return true;
  }
  bool separator(size i) const { return i + 1 == end || src[i + 1] == ' '; }
  bool scalar(node& v, bool flow, bool key) {
    if (peek() == '"') {
      serialization::detail::json_cursor cursor(src, pos, end);
      if (cursor.parse_string(v.text).failed())
        return fail();
      pos = cursor.position();
      v.form = style::quoted;
    } else if (take('\'')) {
      v.form = style::quoted;
      for (;;) {
        if (pos == end)
          return fail();
        if (take('\'')) {
          if (!take('\''))
            break;
          v.text += '\'';
        } else
          v.text += src[pos++];
      }
    } else {
      if (pos == end || view("#,[]{}&*!|>%@\x60").find(peek()) != view::npos)
        return fail();
      if ((peek() == '-' || peek() == '?' || peek() == ':') && separator(pos))
        return fail();
      auto start = pos;
      while (pos < end) {
        if (flow && view(",[]{}").find(peek()) != view::npos)
          break;
        if (peek() == '#' && pos > start && src[pos - 1] == ' ')
          break;
        if (peek() == ':' && separator(pos)) {
          if (!key)
            return fail();
          break;
        }
        ++pos;
      }
      while (pos > start && src[pos - 1] == ' ')
        --pos;
      if (start == pos)
        return fail();
      v.text = src.substr(start, pos - start);
      if (v.text == "---" || v.text.starts_with("--- ") || v.text.starts_with("... ") ||
          v.text == "..." || (key && v.text == "<<"))
        return fail(errc::unsupported);
    }
    return v.text.size() <= limits.max_string_bytes || fail();
  }
  bool field(node& v, names& keys, size depth, bool flow) {
    auto& k = v.children.emplace_back();
    if (!enter(k, depth) || !scalar(k, flow, true))
      return false;
    if (!keys.insert(k.text).second) {
      pos = k.offset;
      return fail(errc::duplicate_field);
    }
    spaces();
    if (!take(':') || (pos < end && peek() != ' '))
      return fail();
    spaces();
    return true;
  }
  bool inline_value(node& v, size depth, bool flow) {
    if (!enter(v, depth))
      return false;
    if (peek() != '[' && peek() != '{')
      return scalar(v, flow, false);
    bool map = src[pos++] == '{';
    v.form = map ? style::mapping : style::sequence;
    char close = map ? '}' : ']';
    spaces();
    if (take(close))
      return true;
    names keys;
    for (size i = 0;; ++i) {
      if (i >= limits.max_container_items)
        return fail();
      if (map && !field(v, keys, depth + 1, true))
        return false;
      if (!inline_value(v.children.emplace_back(), depth + 1, true))
        return false;
      spaces();
      if (take(close))
        return true;
      if (!take(','))
        return fail();
      spaces();
    }
  }
  bool finish(node& v) {
    auto start = pos;
    spaces();
    if (pos < end) {
      if (pos == start || !take('#'))
        return fail();
      v.side = src.substr(pos - 1, end - pos + 1);
    }
    next();
    return true;
  }
  bool literal(node& v, size depth, size parent) {
    if (!enter(v, depth))
      return false;
    v.form = style::literal;
    ++pos;
    bool strip = take('-');
    if (!finish(v))
      return false;
    size pad = 0;
    while (pos < src.size()) {
      auto start = pos;
      spaces();
      if (pos != end) {
        if (pos - start <= parent) {
          pos = start;
          break;
        }
        if (!pad)
          pad = pos - start;
        if (pos - start < pad)
          return fail();
        v.text += src.substr(start + pad, end - start - pad);
      }
      if (end < src.size())
        v.text += '\n';
      next();
    }
    bool clip = !strip && pad && v.text.ends_with('\n');
    while (v.text.ends_with('\n'))
      v.text.pop_back();
    if (clip)
      v.text += '\n';
    return v.text.size() <= limits.max_string_bytes || fail();
  }
  bool dash() const { return peek() == '-' && separator(pos); }
  bool mapping() const {
    if (peek() == '[' || peek() == '{')
      return false;
    bool quoted = peek() == '"' || peek() == '\'';
    char quote = peek();
    for (auto i = pos + (quoted ? 1 : 0); i < end; ++i) {
      if (quoted) {
        if (quote == '"' && src[i] == '\\') {
          ++i;
          continue;
        }
        if (src[i] == quote) {
          if (quote == '\'' && i + 1 < end && src[i + 1] == '\'') {
            ++i;
            continue;
          }
          quoted = false;
        }
      } else {
        if (src[i] == '#' && (i == pos || src[i - 1] == ' '))
          break;
        if (src[i] == ':' && separator(i))
          return true;
      }
    }
    return false;
  }

  // 退回外层时保留该行，避免把下一个字段的注释附到末项。
  bool prefix(node& v, size min, size& indent, size* header = nullptr) {
    while (pos < src.size()) {
      auto start = pos;
      spaces();
      indent = pos - start;
      if (pos == end) {
        if (header)
          *header = v.before.size();
        next();
        continue;
      }
      if (indent < min) {
        pos = start;
        return false;
      }
      if (peek() != '#')
        return true;
      v.before.emplace_back(src.substr(pos, end - pos));
      next();
    }
    return false;
  }
  bool block(node& v, size depth, size indent, node leading = {}) {
    bool seq = dash();
    if (!seq && !mapping()) {
      for (auto& c : leading.before)
        v.before.push_back(std::move(c));
      if (peek() == '|')
        return literal(v, depth, indent);
      return inline_value(v, depth, false) && finish(v);
    }
    if (!enter(v, depth))
      return false;
    v.form = seq ? style::sequence : style::mapping;
    names keys;
    node child = std::move(leading);
    for (size i = 0;; ++i) {
      if (i >= limits.max_container_items || seq != dash())
        return fail();
      auto start = pos;
      if (seq) {
        ++pos;
        spaces();
      } else if (!field(v, keys, depth + 1, false))
        return false;
      if (pos == end || peek() == '#') {
        if (pos != end)
          child.side = src.substr(pos, end - pos);
        next();
        size sub = 0;
        node nested;
        if (!prefix(nested, indent + 1, sub))
          return fail();
        auto side = std::move(child.side);
        child.side.clear();
        if (!block(child, depth + 1, sub, std::move(nested)))
          return false;
        if (!side.empty()) {
          if (!child.side.empty())
            return fail();
          child.side = std::move(side);
        }
      } else if (peek() == '|') {
        if (!literal(child, depth + 1, indent))
          return false;
      } else if (seq && (mapping() || dash())) {
        if (!block(child, depth + 1, indent + pos - start))
          return false;
      } else if (!inline_value(child, depth + 1, false) || !finish(child))
        return false;
      // 空集合写成 [] 或 {} 后，下一行更深的尾注仍属于该集合。
      if (child.children.empty() &&
          (child.form == style::sequence || child.form == style::mapping)) {
        node tail;
        size sub = 0;
        if (prefix(tail, indent + 1, sub))
          return fail();
        child.trailing = std::move(tail.before);
      }
      v.children.push_back(std::move(child));
      child = node{};
      size pad = 0;
      if (!prefix(child, indent, pad)) {
        v.trailing = std::move(child.before);
        return true;
      }
      if (pad != indent)
        return fail();
    }
  }

public:
  parser(view text, value_format_limits budget = {}) : src(text), limits(budget) {}
  result<node, value_format_error> read() {
    if (src.size() > limits.max_bytes || limits.max_depth > 256 ||
        !caors::detail::is_valid_utf8(src))
      return unexpected{value_format_error{errc::invalid_argument, 0}};
    for (size i = 0; i < src.size(); ++i)
      if (static_cast<unsigned char>(src[i]) < 32 && src[i] != '\n' &&
          !(src[i] == '\r' && i + 1 < src.size() && src[i + 1] == '\n'))
        return unexpected{value_format_error{errc::invalid_argument, i}};
    pos = src.starts_with("\xef\xbb\xbf") ? 3 : 0;
    count = 0;
    line();
    node root;
    size indent = 0;
    size head = 0;
    if (!prefix(root, 0, indent, &head) || indent)
      return unexpected{value_format_error{errc::invalid_argument, pos}};
    // 空行隔开文档头注和首字段注释。
    node first;
    if (mapping() || dash()) {

      if (head < root.before.size()) {
        first.before.assign(root.before.begin() + head, root.before.end());
        root.before.resize(head);
      }
    }
    if (!block(root, 1, 0, std::move(first)))
      return unexpected{problem};
    if (pos < src.size()) {
      node tail;
      if (prefix(tail, 0, indent))
        return unexpected{value_format_error{errc::invalid_argument, pos}};
      root.trailing = std::move(tail.before);
    }
    if (pos != src.size())
      return unexpected{value_format_error{errc::invalid_argument, pos}};
    return root;
  }
};

// 仅写出解析成功的语法树，统一使用两格缩进和双引号转义。
class writer {
  caors::string out;
  std::size_t remaining;
  bool add(std::string_view s) {
    if (s.size() > remaining)
      return false;
    remaining -= s.size();
    out += s;
    return true;
  }
  bool atom(const node& v) {
    if (v.form == style::plain)
      return add(v.text);
    if (v.form == style::mapping)
      return add("{}");
    if (v.form == style::sequence)
      return add("[]");
    return serialization::detail::append_json_string(v.text,
                                                     [this](std::string_view s) { return add(s); });
  }
  bool comments(const node& v, std::string_view pad) {
    for (auto& c : v.before)
      if (!add(pad) || !add(c) || !add("\n"))
        return false;
    return true;
  }
  bool emit(const node& v, std::size_t indent) {
    if (v.children.empty())
      return atom(v) && (v.side.empty() || (add(" ") && add(v.side))) && add("\n");
    caors::string pad(indent, ' ');
    bool map = v.form == style::mapping;
    for (std::size_t i = 0; i < v.children.size(); ++i) {
      const auto& child = v.children[i + (map ? 1 : 0)];
      if (!comments(child, pad) || !add(pad))
        return false;
      if (map) {
        if (!atom(v.children[i++]) || !add(":"))
          return false;
      } else if (!add("-"))
        return false;
      if (!child.children.empty() && !child.side.empty() && (!add(" ") || !add(child.side)))
        return false;
      if (!add(child.children.empty() ? " " : "\n") || !emit(child, indent + 2))
        return false;
      for (const auto& comment : child.trailing)
        if (!add(pad) || !add("  ") || !add(comment) || !add("\n"))
          return false;
    }
    return true;
  }

public:
  explicit writer(std::size_t bytes) : remaining(bytes) {}
  result<caors::string> write(const node& v) && {
    // 根集合展开后将行尾注释并入头注，空行避免它被重读为首项注释。
    if (!comments(v, "") ||
        (!v.children.empty() && !v.side.empty() && (!add(v.side) || !add("\n"))) ||
        (!v.children.empty() && (!v.before.empty() || !v.side.empty()) && !add("\n")) ||
        !emit(v, 0))
      return unexpected{error{errc::invalid_argument}};
    for (const auto& c : v.trailing)
      if (!add(c) || !add("\n"))
        return unexpected{error{errc::invalid_argument}};
    return std::move(out);
  }
};
} // namespace caors::serialization::yaml::detail
