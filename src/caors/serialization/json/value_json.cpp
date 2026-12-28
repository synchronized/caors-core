// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../base/utf8.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/yaml.h"
#include "json_string.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace caors::serialization {
namespace {

class text_encoder {
public:
  explicit text_encoder(value_format_limits limits, bool flow = false)
      : limits_(limits), flow_(flow) {}

  result<caors::string> encode(const caors::value& root) {
    if (limits_.max_depth > 256)
      return unexpected{error{errc::invalid_argument}};
    constexpr std::string_view prefix = R"({"$format":"caors.value","$version":)";
    if (!append(prefix))
      return unexpected{failure_};
    const auto version = output_.size();
    if (!append(R"(1,"$value":)") || !node(root, 1) || !append("}"))
      return unexpected{failure_};
    // 只有树中实际出现集合才提升文档版本，不再预遍历整棵树。
    if (has_set_)
      output_[version] = '2';
    return std::move(output_);
  }

  result<caors::string> encode_guided(const data_schema& schema, const caors::value& root) {
    schema_ = schema.nodes();
    if (!guided(schema.root(), root, 1))
      return unexpected{failure_};
    return std::move(output_);
  }

private:
  bool fail(error reason) {
    failure_ = reason;
    return false;
  }

  // 共享逻辑格式的结构片段，用户字符串单独转义，内容中的标点不参与分隔。
  bool append(std::string_view text) { return append_fragment(text.data(), text.size()); }

  // 递归编码时按标量传递片段，避免 Wasm 为每处调用在当前栈帧保留 string_view 临时对象。
  bool append_fragment(const char* data, std::size_t size) {
    std::string_view text{data, size};
    if (flow_) {
      // 语法树最多 256 层，包含逻辑值外的信封和容器包装。
      for (const char c : text) {
        if ((c == '{' || c == '[') && ++physical_depth_ > 256)
          return fail(errc::recursion_limit);
        if (c == '}' || c == ']')
          --physical_depth_;
      }
      for (auto i = text.find_first_of(":,"); i != text.npos; i = text.find_first_of(":,")) {
        if (!bytes(text.substr(0, i + 1)) || !bytes(" "))
          return false;
        text.remove_prefix(i + 1);
      }
    }
    return bytes(text);
  }

  bool bytes(std::string_view text) {
    if (text.size() > limits_.max_bytes - output_.size())
      return fail(std::make_error_code(std::errc::value_too_large));
    output_.append(text);
    return true;
  }

  bool quoted(std::string_view text) {
    if (text.size() > limits_.max_string_bytes)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (text.size() > limits_.max_bytes - output_.size())
      return fail(std::make_error_code(std::errc::value_too_large));
    if (!caors::detail::is_valid_utf8(text))
      return fail(std::make_error_code(std::errc::illegal_byte_sequence));
    return detail::append_json_string(text, [this](std::string_view part) { return bytes(part); });
  }

  bool uuid(caors::guid id) {
    std::array<char, caors::guid::text_size> buffer;
    return append("\"") && append(id.format_to(buffer)) && append("\"");
  }

  template <typename T> bool number(T v, bool as_key = false) {
    std::array<char, 64> buffer;
    const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), v);
    if (ec != std::errc{})
      return fail(std::make_error_code(ec));
    const std::string_view text{buffer.data(), static_cast<std::size_t>(end - buffer.data())};
    return as_key ? quoted(text) : append(text);
  }

  template <typename T> bool floating(T v) {
    if (std::isnan(v))
      return append("\"nan\"");
    if (std::isinf(v))
      return append(v < 0 ? "\"-inf\"" : "\"+inf\"");
    return number(v);
  }

  bool binary(std::span<const std::byte> bytes) {
    if (bytes.size() > limits_.max_binary_bytes)
      return fail(std::make_error_code(std::errc::value_too_large));
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!append("\""))
      return false;
    while (!bytes.empty()) {
      const auto count = std::min<std::size_t>(3, bytes.size());
      const unsigned a = std::to_integer<unsigned>(bytes[0]);
      const unsigned b = count > 1 ? std::to_integer<unsigned>(bytes[1]) : 0U;
      const unsigned c = count > 2 ? std::to_integer<unsigned>(bytes[2]) : 0U;
      const char group[]{alphabet[a >> 2], alphabet[((a & 3U) << 4) | (b >> 4)],
                         count > 1 ? alphabet[((b & 15U) << 2) | (c >> 6)] : '=',
                         count > 2 ? alphabet[c & 63U] : '='};
      if (!append({group, sizeof(group)}))
        return false;
      bytes = bytes.subspan(count);
    }
    return append("\"");
  }

  bool record(const caors::value_record& v, std::size_t depth) {
    if (v.fields.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (v.type && !(append(R"(,"$type":)") && uuid(v.type)))
      return false;
    if (!append(R"(,"$value":{)"))
      return false;
    for (const auto& field : v.fields) {
      if ((&field != &v.fields.front() && !append(",")) || !quoted(field.name) || !append(":") ||
          !node(field.content, depth + 1))
        return false;
    }
    return append("}");
  }

  bool sequence(const caors::value_sequence& v, std::size_t depth) {
    if (v.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    const bool identified = v.mode() == caors::sequence_mode::identified;
    if (!append(identified ? R"(,"$mode":"identified","$value":[)"
                           : R"(,"$mode":"positional","$value":[)"))
      return false;
    for (std::size_t i = 0; i < v.size(); ++i) {
      if (i != 0 && !append(","))
        return false;
      if (identified &&
          !(append(R"({"$id":)") && uuid(*v.identity_at(i)) && append(R"(,"$value":)")))
        return false;
      if (!node(v[i], depth + 1) || (identified && !append("}")))
        return false;
    }
    return append("]");
  }

  bool map(const caors::value_map& v, std::size_t depth) {
    if (v.entries.size() > limits_.max_container_items)
      return fail(std::make_error_code(std::errc::value_too_large));
    if (!append(R"(,"$value":[)"))
      return false;
    for (const auto& entry : v.entries) {
      if ((&entry != &v.entries.front() && !append(",")) || !append("[") ||
          !node(entry.key, depth + 1) || !append(",") || !node(entry.content, depth + 1) ||
          !append("]"))
        return false;
    }
    return append("]");
  }

  bool tagged(const caors::tagged_value& v, std::size_t depth) {
    if (const auto* global = std::get_if<caors::global_tag>(&v.tag)) {
      if (!append(R"(,"$type":)") || !uuid(global->id))
        return false;
    } else {
      const auto& scoped = std::get<caors::scoped_tag>(v.tag);
      if (!append(R"(,"$domain":)") || !uuid(scoped.domain) || !append(R"(,"$case":)") ||
          !number(scoped.id))
        return false;
    }
    return append(R"(,"$value":)") && node(v.content, depth + 1);
  }

  // 普通 JSON 的键已有 Schema，整数用十进制文本以保留全部 64 位精度。
  bool map_key(const caors::value& key) {
    if (auto* text = key.as_string())
      return quoted(*text);
    if (auto* id = key.get_if<caors::guid>()) {
      std::array<char, caors::guid::text_size> buffer;
      return quoted(id->format_to(buffer));
    }
    if (auto* n = key.get_if<std::int64_t>())
      return number(*n, true);
    if (auto* n = key.get_if<std::uint64_t>())
      return number(*n, true);
    return fail(errc::invalid_type);
  }

  // 调用前已校验整个值，按同一快照解释字段与标记，不再查询原生类型。
  bool guided(std::size_t index, const caors::value& v, std::size_t depth) {
    const auto& schema = schema_[index];
    if (auto* opt = std::get_if<schema_optional>(&schema))
      return v.kind() == caors::value_kind::null ? append("null") : guided(opt->element, v, depth);
    if (std::holds_alternative<schema_opaque>(schema))
      return node(v, depth);
    if (auto* r = v.as_record()) {
      const auto& fields = std::get<schema_record>(schema).fields;
      if (!append("{"))
        return false;
      for (const auto& field : r->fields) {
        const auto it = std::ranges::lower_bound(fields, field.name, {}, &schema_field::name);
        if ((&field != &r->fields.front() && !append(",")) || !quoted(field.name) || !append(":") ||
            !guided(it->child, field.content, depth + 1))
          return false;
      }
      return append("}");
    }
    if (auto* seq = v.as_sequence()) {
      const auto child = std::get<schema_sequence>(schema).element;
      if (!append("["))
        return false;
      for (std::size_t i = 0; i < seq->size(); ++i) {
        if (i != 0 && !append(","))
          return false;
        if (seq->mode() == caors::sequence_mode::identified &&
            (!append(R"({"$id":)") || !uuid(*seq->identity_at(i)) || !append(R"(,"$value":)")))
          return false;
        if (!guided(child, (*seq)[i], depth + 1) ||
            (seq->mode() == caors::sequence_mode::identified && !append("}")))
          return false;
      }
      return append("]");
    }
    if (auto* set = v.as_set()) {
      if (!append("["))
        return false;
      const auto element = std::get<schema_set>(schema).element;
      for (const auto& item : set->elements)
        if ((&item != &set->elements.front() && !append(",")) || !guided(element, item, depth + 1))
          return false;
      return append("]");
    }
    if (auto* map = v.as_map()) {
      const auto& def = std::get<schema_map>(schema);
      if (!append("{"))
        return false;
      for (const auto& e : map->entries) {
        if ((&e != &map->entries.front() && !append(",")) || !map_key(e.key) || !append(":") ||
            !guided(def.mapped, e.content, depth + 1))
          return false;
      }
      return append("}");
    }
    if (auto* tagged = v.as_tagged()) {
      const auto& cases = std::get<schema_tagged>(schema).cases;
      auto it = std::ranges::find(cases, tagged->tag, &schema_case::tag);
      if (auto* g = std::get_if<caors::global_tag>(&tagged->tag)) {
        if (!append(R"({"$type":)") || !uuid(g->id))
          return false;
      } else if (!append(R"({"$case":)") || !number(std::get<caors::scoped_tag>(tagged->tag).id))
        return false;
      return append(R"(,"$value":)") && guided(it->child, tagged->content, depth + 1) &&
             append("}");
    }
    if (auto* s = v.as_string())
      return quoted(*s);
    if (auto* id = v.get_if<caors::guid>())
      return uuid(*id);
    if (auto* b = v.get_if<caors::shared_byte_buffer>())
      return binary(b->view());
    if (auto* b = v.get_if<bool>())
      return append(*b ? "true" : "false");
    if (auto* n = v.get_if<std::int64_t>())
      return number(*n);
    if (auto* n = v.get_if<std::uint64_t>())
      return number(*n);
    if (auto* n = v.get_if<float>())
      return std::isfinite(*n) ? number(*n) : fail(errc::invalid_argument);
    if (auto* n = v.get_if<double>())
      return std::isfinite(*n) ? number(*n) : fail(errc::invalid_argument);
    return append("null");
  }

  bool has_set_ = false;
  std::span<const schema_node> schema_;
  bool node(const caors::value& v, std::size_t depth) {
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit);
    if (nodes_ == limits_.max_nodes)
      return fail(std::make_error_code(std::errc::value_too_large));
    ++nodes_;
    return append(R"({"$kind":)") && payload(v, depth) && append("}");
  }

  bool payload(const caors::value& v, std::size_t depth) {
    using enum caors::value_kind;
    switch (v.kind()) {
    case null:
      return append(R"("null")");
    case boolean:
      return append(R"("bool","$value":)") && append(*v.get_if<bool>() ? "true" : "false");
    case int64:
      return append(R"("i64","$value":")") && number(*v.get_if<std::int64_t>()) && append("\"");
    case uint64:
      return append(R"("u64","$value":")") && number(*v.get_if<std::uint64_t>()) && append("\"");
    case float32:
      return append(R"("f32","$value":)") && floating(*v.get_if<float>());
    case float64:
      return append(R"("f64","$value":)") && floating(*v.get_if<double>());
    case guid:
      return append(R"("guid","$value":)") && uuid(*v.get_if<caors::guid>());
    case string:
      return append(R"("string","$value":)") && quoted(*v.as_string());
    case binary:
      return append(R"("binary","$value":)") &&
             this->binary(v.get_if<caors::shared_byte_buffer>()->view());
    case record:
      return append(R"("record")") && this->record(*v.as_record(), depth);
    case sequence:
      return append(R"("sequence")") && this->sequence(*v.as_sequence(), depth);
    case set: {
      has_set_ = true;
      const auto& items = v.as_set()->elements;
      if (items.size() > limits_.max_container_items)
        return fail(std::make_error_code(std::errc::value_too_large));
      if (!append(R"("set","$value":[)"))
        return false;
      for (const auto& item : items)
        if ((&item != &items.front() && !append(",")) || !node(item, depth + 1))
          return false;
      return append("]");
    }
    case map:
      return append(R"("map")") && this->map(*v.as_map(), depth);
    case tagged:
      return append(R"("tagged")") && this->tagged(*v.as_tagged(), depth);
    }
    return fail(errc::invalid_type);
  }

  value_format_limits limits_;
  bool flow_;
  std::size_t physical_depth_ = 0;
  caors::string output_;
  std::size_t nodes_ = 0;
  error failure_;
};

result<caors::string, schema_error> encode_checked(const data_schema& schema, const caors::value& v,
                                                   value_format_limits limits, bool flow) {
  auto valid = schema.validate(v, limits);
  if (!valid)
    return unexpected{std::move(valid).error()};
  auto encoded = text_encoder{limits, flow}.encode_guided(schema, v);
  if (!encoded)
    return unexpected{schema_error{encoded.error(), schema.root()}};
  return std::move(*encoded);
}
} // namespace
result<caors::string> json::encode(const caors::value& root, value_format_limits limits) {
  return text_encoder{limits}.encode(root);
}
result<caors::string> yaml::encode(const caors::value& root, value_format_limits limits) {
  return text_encoder{limits, true}.encode(root);
}
result<caors::string, schema_error> yaml::encode(const data_schema& schema, const caors::value& v,
                                                 value_format_limits limits) {
  return encode_checked(schema, v, limits, true);
}
result<caors::string, schema_error> json::encode(const data_schema& schema, const caors::value& v,
                                                 value_format_limits limits) {
  return encode_checked(schema, v, limits, false);
}
} // namespace caors::serialization
