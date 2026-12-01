// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "detail/plan_set_data.h"

#include <algorithm>

namespace caors::serialization {
namespace {

using detail::plan_node;
using detail::plan_set_data;
using status = result<void, plan_error>;

unexpected<plan_error> failure(error cause) { return unexpected{plan_error{cause}}; }

unexpected<plan_error> at_field(plan_error reason, const base::string& name) {
  reason.path.insert(reason.path.begin(), name);
  return unexpected{std::move(reason)};
}

bool can_construct(const meta::type& type) {
  const auto* ops = type.get_raw_ops<meta::value_storage_ops>();
  return ops && ops->ops.default_construct && ops->ops.destroy;
}

bool scalar_writable(const meta::type& type) {
  if (type.id() == meta::detail::static_type_id<base::guid>())
    return true;
  const auto* ops = type.get_raw_ops<meta::scalar_ops>();
  if (!ops || ops->string_borrows_input)
    return false;
  using enum meta::scalar_kind;
  switch (ops->kind) {
  case boolean:
    return ops->from_bool != nullptr;
  case character:
  case string:
    return ops->from_string != nullptr;
  case signed_integer:
    return ops->accept_i64 && ops->from_i64;
  case unsigned_integer:
    return ops->accept_u64 && ops->from_u64;
  case floating_point:
    return type.id() == meta::detail::static_type_id<float>() ||
           type.id() == meta::detail::static_type_id<double>();
  case none:
    return false;
  }
  return false;
}

status qualify(const plan_set_data& plans, std::size_t index, base::vector<bool>& seen,
               std::size_t depth, bool capture, bool write) {
  if (seen[index])
    return {};
  if (depth > 256)
    return failure(errc::recursion_limit);
  seen[index] = true;
  const auto& node = plans.nodes[index];
  if (write && node.scalar && !scalar_writable(node.native))
    return failure(errc::unsupported);
  for (const auto& field : node.fields) {
    const auto& child = plans.nodes[field.child];
    const auto* storage = child.native.get_raw_ops<meta::value_storage_ops>();
    if (capture && !field.binding.can_borrow() && (!storage || !storage->ops.clone))
      return at_field(plan_error{errc::unsupported}, field.name);
    if (write && !field.binding.can_borrow_mutable()) {
      // 按值 setter 的部分记录必须能够复制现有子对象，以保留缺失字段。
      if (!field.binding.can_set() || !storage ||
          (child.scalar ? !can_construct(child.native) : !storage->ops.clone))
        return at_field(plan_error{errc::unsupported}, field.name);
    }
    auto checked = qualify(plans, field.child, seen, depth + 1, capture, write);
    if (!checked)
      return at_field(std::move(checked).error(), field.name);
  }
  return {};
}

template <typename T> error exact(const core::value& input, void* dest) {
  const auto* v = input.get_if<T>();
  if (!v)
    return errc::invalid_type;
  if (dest)
    *static_cast<T*>(dest) = *v;
  return {};
}

// dest 为空时只验证，数值范围与写入使用同一份原生操作表。
error scalar_value(const plan_node& node, const core::value& input, void* dest,
                   const execution_options& options) {
  const auto id = node.native.id();
  if (id == meta::detail::static_type_id<base::guid>())
    return exact<base::guid>(input, dest);
  if (id == meta::detail::static_type_id<float>())
    return exact<float>(input, dest);
  if (id == meta::detail::static_type_id<double>())
    return exact<double>(input, dest);
  const auto& ops = *node.native.get_raw_ops<meta::scalar_ops>();
  using enum meta::scalar_kind;
  switch (ops.kind) {
  case boolean: {
    auto v = input.get_if<bool>();
    if (!v)
      return errc::invalid_type;
    if (dest && !ops.from_bool(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case signed_integer: {
    auto v = input.get_if<std::int64_t>();
    if (!v)
      return errc::invalid_type;
    if (!ops.accept_i64(*v))
      return std::make_error_code(std::errc::result_out_of_range);
    if (dest && !ops.from_i64(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case unsigned_integer: {
    auto v = input.get_if<std::uint64_t>();
    if (!v)
      return errc::invalid_type;
    if (!ops.accept_u64(*v))
      return std::make_error_code(std::errc::result_out_of_range);
    if (dest && !ops.from_u64(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case character:
  case string: {
    const auto* text = input.as_string();
    if (!text)
      return errc::invalid_type;
    if (text->size() > options.max_string_bytes)
      return std::make_error_code(std::errc::value_too_large);
    if (ops.kind == character && text->size() != 1)
      return errc::invalid_argument;
    if (id == meta::detail::static_type_id<base::string_name>() && !options.allow_intern) {
      auto name = base::string_name::find(*text);
      if (!name)
        return errc::not_found;
      if (dest)
        *static_cast<base::string_name*>(dest) = *name;
    } else if (dest && !ops.from_string(dest, *text)) {
      return errc::invalid_argument;
    }
    return {};
  }
  default:
    return errc::unsupported;
  }
}

status preflight(const plan_set_data& plans, std::size_t index, const core::value& input,
                 const execution_options& options, std::size_t depth, std::size_t& remaining) {
  if (depth > options.max_depth)
    return failure(errc::recursion_limit);
  if (!remaining)
    return failure(std::make_error_code(std::errc::value_too_large));
  --remaining;
  const auto& node = plans.nodes[index];
  if (node.scalar) {
    if (auto cause = scalar_value(node, input, nullptr, options))
      return failure(cause);
    return {};
  }
  const auto* record = input.as_record();
  if (!record || record->type != node.guid)
    return failure(errc::invalid_type);
  if (record->fields.size() > options.max_container_items)
    return failure(std::make_error_code(std::errc::value_too_large));
  // 计划字段和不可变记录都按逻辑名称排序。合并扫描无需临时表，也不会触发原生访问器。
  auto incoming = record->fields.begin();
  const auto end = record->fields.end();
  for (const auto& field : node.fields) {
    while (incoming != end && incoming->name < field.name) {
      if (!options.ignore_unknown_fields)
        return at_field(plan_error{errc::invalid_field}, incoming->name);
      ++incoming;
    }
    if (incoming == end || incoming->name != field.name) {
      if (field.required)
        return at_field(plan_error{errc::not_found}, field.name);
      continue;
    }
    auto checked = preflight(plans, field.child, incoming->content, options, depth + 1, remaining);
    if (!checked)
      return at_field(std::move(checked).error(), field.name);
    ++incoming;
  }
  if (incoming != end && !options.ignore_unknown_fields)
    return at_field(plan_error{errc::invalid_field}, incoming->name);
  return {};
}

status restore(const plan_set_data& plans, std::size_t index, const meta::any_ref& target,
               const core::value& input, const execution_options& options) {
  const auto& node = plans.nodes[index];
  if (!target.mutable_data())
    return failure(errc::invalid_field);
  if (node.scalar) {
    if (auto cause = scalar_value(node, input, target.mutable_data(), options))
      return failure(cause);
    return {};
  }
  const auto& fields = input.as_record()->fields;
  auto incoming = fields.begin();
  for (const auto& field : node.fields) {
    while (incoming != fields.end() && incoming->name < field.name)
      ++incoming;
    if (incoming == fields.end() || incoming->name != field.name)
      continue;
    const auto& value = (incoming++)->content;
    meta::any candidate;
    meta::any_ref child;
    if (field.binding.can_borrow_mutable()) {
      child = field.binding.borrow_mutable(target);
    } else {
      candidate =
          plans.nodes[field.child].scalar
              ? meta::any::default_construct(field.binding.value_type(), options.scratch_resource)
              : field.binding.read(target, options.scratch_resource);
      child = candidate.ref();
    }
    auto restored = restore(plans, field.child, child, value, options);
    if (!restored)
      return at_field(std::move(restored).error(), field.name);
    if (candidate && !field.binding.set(target, candidate))
      return at_field(plan_error{errc::invalid_field}, field.name);
  }
  return {};
}

status validate_input(const plan_set_data& data, std::size_t index, const core::value& input,
                      const execution_options& options) {
  if (options.max_depth > 256)
    return failure(errc::invalid_argument);
  auto remaining = options.max_nodes;
  return preflight(data, index, input, options, 1, remaining);
}

} // namespace

result<void, plan_error> detail::qualify_operations(const plan_set_data& plans, std::size_t index,
                                                    plan_operation requested) {
  const auto needs = [requested](plan_operation op) {
    return (static_cast<unsigned>(requested) & static_cast<unsigned>(op)) != 0;
  };
  if (needs(plan_operation::construct) && !can_construct(plans.nodes[index].native))
    return failure(errc::unsupported);
  base::vector<bool> seen(plans.nodes.size());
  return qualify(plans, index, seen, 1, needs(plan_operation::capture),
                 requested != plan_operation::capture);
}

result<meta::any, plan_error> plan::construct(const core::value& input,
                                              execution_options options) const {
  if (!permits(plan_operation::construct))
    return failure(errc::unsupported);
  auto checked = validate_input(*data_, index_, input, options);
  if (!checked)
    return unexpected{std::move(checked).error()};
  auto candidate =
      meta::any::default_construct(data_->nodes[index_].native, options.result_resource);
  if (!candidate)
    return failure(errc::invalid_type);
  auto restored = restore(*data_, index_, candidate.ref(), input, options);
  if (!restored)
    return unexpected{std::move(restored).error()};
  return candidate;
}

result<void, plan_error> plan::restore_into(const meta::any_ref& target, const core::value& input,
                                            execution_options options) const {
  if (!permits(plan_operation::restore_into))
    return failure(errc::unsupported);
  if (!target.mutable_data() || !data_->registry.owns(target.get_type()) ||
      target.get_type().id() != data_->nodes[index_].native.id())
    return failure(errc::invalid_type);
  auto checked = validate_input(*data_, index_, input, options);
  if (!checked)
    return checked;
  return restore(*data_, index_, target, input, options);
}

} // namespace caors::serialization
