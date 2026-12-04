// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/deque.h"
#include "../detail/guided_decode.h"
#include "caors/serialization/json.h"

#include "caors/serialization/json/field_reader.h"
#include "caors/serialization/json/writer.h"

#include "caors/core/value/builder.h"
#include "caors/core/value/numeric.h"
#include "plan_set_data.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace caors::serialization {
namespace {

using core::value;
using detail::plan_node;
using detail::plan_set_data;

unexpected<plan_error> failed(error cause) { return unexpected{plan_error{cause}}; }

unexpected<plan_error> in_field(plan_error reason, std::string_view name) {
  reason.path.emplace(reason.path.begin(), name);
  return unexpected{std::move(reason)};
}

// Optional 与显式 representation 共用内部值的物理形状，均不增加文档深度。
const plan_node& wire_node(const plan_set_data& plans, std::size_t index, bool is_null) {
  const plan_node* node = &plans.nodes[index];
  while (node->representation || (node->optional && !is_null))
    node = &plans.nodes[node->element_node];
  return *node;
}

result<value, plan_error> read_scalar(field_reader& input, const plan_node& node,
                                      const execution_options& options) {
  using enum meta::cap::scalar_kind;
  const auto kind = node.scalar_binding ? node.scalar_binding->ops.kind : none;
  if (node.reference || node.enumeration || kind == string || kind == character || kind == none) {
    base::string text{base::allocator<char>{options.scratch_resource}};
    if (auto status = input.read_string(text))
      return failed(status);
    if (text.size() > options.max_string_bytes)
      return failed(std::make_error_code(std::errc::value_too_large));
    if (node.reference || (!node.enumeration && kind == none)) {
      auto id = base::guid::parse(text);
      if (!id)
        return failed(errc::invalid_argument);
      return value{*id};
    }
    return value{std::string_view{text}};
  }
  if (kind == boolean) {
    bool b{};
    if (auto status = input.read_bool(b))
      return failed(status);
    return value{b};
  }
  auto mismatch = [](error status) {
    return status == errc::unsupported || status == errc::invalid_type;
  };
  if (kind == floating_point) {
    double n{};
    if (auto status = input.read_f64(n); !status) {
      if (!std::isfinite(n))
        return failed(errc::invalid_argument);
      if (!node.scalar_binding->ops.holds<float>())
        return value{n};
      if (std::abs(n) > (std::numeric_limits<float>::max)())
        return failed(std::make_error_code(std::errc::result_out_of_range));
      return value{static_cast<float>(n)};
    } else if (!mismatch(status))
      return failed(status);
  }
  // MessagePack 可把小正数存为无符号整数。先保留输入位宽，再转换到计划声明的逻辑类型。
  auto canonical = [&]<typename T>(T n) -> result<value, plan_error> {
    auto convert = [&]<typename To>() -> result<value, plan_error> {
      auto result = core::numeric_cast<To>(value{n});
      if (!result)
        return failed(std::make_error_code(std::errc::result_out_of_range));
      return value{*result};
    };
    if (kind == signed_integer)
      return convert.template operator()<std::int64_t>();
    if (kind == unsigned_integer)
      return convert.template operator()<std::uint64_t>();
    return node.scalar_binding->ops.holds<float>() ? convert.template operator()<float>()
                                                   : convert.template operator()<double>();
  };
  std::int64_t i{};
  if (auto status = input.read_i64(i); !status)
    return canonical(i);
  else if (!mismatch(status))
    return failed(status);
  std::uint64_t u{};
  if (auto status = input.read_u64(u); !status)
    return canonical(u);
  else
    return failed(status);
}

class indexed_document final : public reader {
public:
  explicit indexed_document(memory_resource* resource)
      : atoms(base::allocator<value>{resource}),
        containers(base::allocator<detail::indexed_container>{resource}) {}
  reader_node root() const noexcept override { return *root_node; }
  base::deque<value> atoms;
  base::deque<detail::indexed_container> containers;
  std::optional<reader_node> root_node;
};

class config_reader {
public:
  config_reader(field_reader& input, const plan_set_data& plans, const execution_options& options,
                indexed_document& document)
      : input_(input), plans_(plans), options_(options), remaining_(options.max_nodes),
        document_(document) {}

  result<reader_node, plan_error> read(std::size_t index, std::size_t depth) {
    if (depth > options_.max_depth)
      return failed(errc::recursion_limit);
    if (!remaining_)
      return failed(std::make_error_code(std::errc::value_too_large));
    --remaining_;
    const bool is_null = input_.is_null();
    const auto& node = wire_node(plans_, index, is_null);
    if (!node.supports_config())
      return failed(errc::unsupported);
    if (is_null)
      return reader_node{document_.atoms.emplace_back()};
    if (node.sequence)
      return read_sequence(node, depth);
    if (node.is_scalar() || node.reference || node.enumeration) {
      auto atom = read_scalar(input_, node, options_);
      if (!atom)
        return unexpected{std::move(atom).error()};
      return reader_node{document_.atoms.emplace_back(std::move(*atom))};
    }
    return read_record(node, depth);
  }

private:
  result<reader_node, plan_error> read_record(const plan_node& node, std::size_t depth) {
    if (auto status = input_.begin_object(node.fields.size()))
      return failed(status);
    auto& container = add_container(core::value_kind::record, node.guid);
    auto& fields = container.children;
    for (std::size_t i = 0;; ++i) {
      auto name = input_.field_name_at(i);
      if (!name) {
        if (name.error() == errc::not_found)
          break;
        return failed(name.error());
      }
      if (i >= options_.max_container_items || name->size() > options_.max_string_bytes)
        return failed(std::make_error_code(std::errc::value_too_large));
      const auto field =
          std::ranges::lower_bound(node.fields, *name, {}, &detail::plan_field::name);
      if (field == node.fields.end() || field->name != *name) {
        if (options_.ignore_unknown_fields)
          continue;
        return in_field(plan_error{errc::invalid_field}, *name);
      }
      const field_schema schema{string_name{field->name}};
      if (auto status = input_.begin_field(schema))
        return in_field(plan_error{status}, field->name);
      auto child = read(field->child, depth + 1);
      if (!child)
        return in_field(std::move(child).error(), field->name);
      if (auto status = input_.end_field())
        return in_field(plan_error{status}, field->name);
      fields.push_back(
          {base::string{field->name, base::allocator<char>{options_.result_resource}}, *child});
    }
    if (auto status = input_.end_object())
      return failed(status);
    std::ranges::sort(fields, {}, &detail::indexed_child::name);
    auto duplicate = std::ranges::adjacent_find(fields, {}, &detail::indexed_child::name);
    if (duplicate != fields.end())
      return in_field(plan_error{errc::duplicate_name}, duplicate->name);
    return reader_node{container};
  }

  result<reader_node, plan_error> read_sequence(const plan_node& node, std::size_t depth) {
    std::size_t count{};
    if (auto status = input_.begin_array(count))
      return failed(status);
    if (count > options_.max_container_items || count > remaining_)
      return failed(std::make_error_code(std::errc::value_too_large));
    auto& container = add_container(core::value_kind::sequence, {});
    container.children.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      if (auto status = input_.begin_element(i))
        return detail::at_index(plan_error{status}, i);
      auto child = read(node.element_node, depth + 1);
      if (!child)
        return detail::at_index(std::move(child).error(), i);
      if (auto status = input_.end_element())
        return detail::at_index(plan_error{status}, i);
      container.children.push_back({{}, *child});
    }
    if (auto status = input_.end_array())
      return failed(status);
    return reader_node{container};
  }

  detail::indexed_container& add_container(core::value_kind kind, base::guid guid) {
    document_.containers.push_back(
        {kind, guid,
         base::vector<detail::indexed_child>{
             base::allocator<detail::indexed_child>{options_.result_resource}}});
    return document_.containers.back();
  }
  field_reader& input_;
  const plan_set_data& plans_;
  const execution_options& options_;
  std::size_t remaining_;
  indexed_document& document_;
};

} // namespace

result<std::unique_ptr<reader>, plan_error>
detail::format_plan::index(const plan& compiled, field_reader& input,
                           const execution_options& options) {
  auto result = std::make_unique<indexed_document>(options.result_resource);
  config_reader parser{input, *compiled.data_, options, *result};
  auto root = parser.read(compiled.index_, 1);
  if (!root)
    return unexpected{std::move(root).error()};
  result->root_node = *root;
  return std::unique_ptr<reader>{std::move(result)};
}

std::unique_ptr<reader> detail::format_plan::document(core::value value) {
  class owned_reader final : public reader {
  public:
    explicit owned_reader(core::value v) : value_(std::move(v)) {}
    reader_node root() const noexcept override { return reader_node{value_}; }

  private:
    core::value value_;
  };
  return std::make_unique<owned_reader>(std::move(value));
}

result<base::string, plan_error> json::encode(const plan& compiled, meta::const_any_ref host,
                                              execution_options options) {
  const detail::diagnostic_context context{compiled.root_type(), plan_phase::encode};
  const auto& format = detail::format_plan::for_root(compiled);
  if (!format.direct_io) {
    auto v = compiled.capture(host, options);
    if (!v)
      return context.fail(std::move(v).error());
    auto text = json::encode(format.schema, *v, detail::format_limits(options));
    if (!text)
      return context.fail(text.error().cause);
    return base::string{std::move(*text), base::allocator<char>{options.result_resource}};
  }
  base::string result{base::allocator<char>{options.result_resource}};
  json::writer output{result, {}, options.scratch_resource};
  auto written = compiled.write(output, host, options);
  if (!written)
    return context.fail(std::move(written).error());
  if (result.size() > options.max_bytes)
    return context.fail(std::make_error_code(std::errc::value_too_large));
  return result;
}

result<std::unique_ptr<reader>, plan_error>
json::open_reader(const plan& compiled, std::string_view text, execution_options options) {
  const detail::diagnostic_context context{compiled.root_type(), plan_phase::decode};
  if (text.size() > options.max_bytes)
    return context.fail(std::make_error_code(std::errc::value_too_large));
  if (!options.max_depth)
    return context.fail(errc::recursion_limit);
  if (options.max_depth > 256)
    return context.fail(errc::invalid_argument);
  const auto& format = detail::format_plan::for_root(compiled);
  if (!format.direct_io) {
    detail::decode_segments path;
    auto v = detail::decode_document(format.schema, text, detail::format_limits(options), {&path});
    if (!v)
      return context.fail(plan_error{
          .cause = v.error().cause, .path = std::move(path), .offset = v.error().offset});
    return detail::format_plan::document(std::move(*v));
  }
  json::field_reader input{text,
                           {.max_parse_depth = static_cast<std::uint32_t>(options.max_depth),
                            .duplicate_key_policy = json::duplicate_key_policy::reject},
                           options.scratch_resource};
  // 跳过未知字段前仍须检查其完整载荷，包括嵌套重名和数值溢出。
  if (options.ignore_unknown_fields) {
    if (auto status = input.validate())
      return context.fail(status);
  }
  return context.finish(detail::format_plan::index(compiled, input, options));
}
result<void, plan_error> json::restore_into(const plan& compiled, const meta::any_ref& host,
                                            std::string_view text, execution_options options) {
  auto temporary = options;
  temporary.result_resource = options.scratch_resource;
  auto input = json::open_reader(compiled, text, temporary);
  if (!input)
    return unexpected{std::move(input).error()};
  return compiled.restore_into(host, (*input)->root(), options);
}

} // namespace caors::serialization
