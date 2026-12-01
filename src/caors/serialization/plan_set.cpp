// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/plan_set.h"

#include "caors/meta/property_reader.h"
#include "caors/serialization/error.h"
#include "detail/utf8.h"

#include <algorithm>

namespace caors::serialization {
namespace detail {

struct plan_field {
  base::string name;
  meta::property_reader reader;
  std::size_t child;
};

using scalar_reader = result<core::value, plan_error> (*)(const meta::any_ref&);

struct plan_node {
  base::guid guid{};
  scalar_reader scalar = nullptr;
  base::vector<plan_field> fields{};
};

struct plan_set_data {
  meta::registry_ref registry;
  base::vector<plan_node> nodes{};
  base::map<std::uint64_t, std::size_t> roots{};
};

} // namespace detail

namespace {

unexpected<plan_error> failure(error cause) { return unexpected{plan_error{cause}}; }

unexpected<plan_error> at_field(plan_error reason, std::string_view name) {
  reason.path.emplace(reason.path.begin(), name);
  return unexpected{std::move(reason)};
}

template <typename T, auto Convert>
result<core::value, plan_error> read_scalar(const meta::any_ref& input) {
  const auto* ops = input.get_type().get_raw_ops<meta::scalar_ops>();
  T value{};
  if (!ops || !(ops->*Convert) || !(ops->*Convert)(input.data(), value))
    return failure(errc::invalid_type);
  return core::value{value};
}

template <typename T> result<core::value, plan_error> read_exact(const meta::any_ref& input) {
  return core::value{*static_cast<const T*>(input.data())};
}

detail::scalar_reader scalar_strategy(const meta::type& type) {
  if (type.id() == meta::detail::static_type_id<base::guid>())
    return &read_exact<base::guid>;
  const auto* ops = type.get_raw_ops<meta::scalar_ops>();
  if (!ops || !ops->valid() || ops->string_borrows_input)
    return nullptr;
  using enum meta::scalar_kind;
  switch (ops->kind) {
  case boolean:
    return ops->to_bool ? &read_scalar<bool, &meta::scalar_ops::to_bool> : nullptr;
  case signed_integer:
    return ops->size <= sizeof(std::int64_t) && ops->to_i64
               ? &read_scalar<std::int64_t, &meta::scalar_ops::to_i64>
               : nullptr;
  case unsigned_integer:
    return ops->size <= sizeof(std::uint64_t) && ops->to_u64
               ? &read_scalar<std::uint64_t, &meta::scalar_ops::to_u64>
               : nullptr;
  case character:
  case string:
    return ops->to_string ? &read_scalar<std::string_view, &meta::scalar_ops::to_string> : nullptr;
  case floating_point:
    if (type.id() == meta::detail::static_type_id<float>())
      return &read_exact<float>;
    if (type.id() == meta::detail::static_type_id<double>())
      return &read_exact<double>;
    return nullptr;
  case none:
    return nullptr;
  }
  return nullptr;
}

class plan_compiler {
public:
  explicit plan_compiler(detail::plan_set_data& plans) : plans_(plans) {}

  result<std::size_t, plan_error> compile(const meta::type& type, std::size_t depth) {
    const auto previous = indices_.find(type.id().value());
    if (previous != indices_.end())
      return previous->second;
    if (depth > 256)
      return failure(errc::recursion_limit);
    const auto index = plans_.nodes.size();
    indices_.emplace(type.id().value(), index);
    plans_.nodes.emplace_back();
    const auto* policy = type.get_raw_ops<record>();
    auto scalar = scalar_strategy(type);
    if (scalar) {
      if (policy)
        return failure(errc::invalid_type);
      plans_.nodes[index].scalar = scalar;
      return index;
    }
    if (!policy || !type.guid() || type.kind() != meta::type_kind::value || type.is_scalar())
      return failure(errc::unsupported);
    plans_.nodes[index].guid = type.guid().value;

    base::set<std::string_view> names;
    for (std::size_t i = 0; i < type.property_count(); ++i) {
      const auto property = type.property_at(i);
      const auto source = property.name().view();
      const field* option = property.annotation<field>();
      const auto selection = option ? option->policy : field_policy::inherit;
      if (selection == field_policy::exclude ||
          (selection == field_policy::inherit && policy->policy == record_policy::explicit_only))
        continue;
      const auto name = option && !option->name.empty() ? std::string_view{option->name} : source;
      if (!detail::is_valid_utf8(name))
        return at_field(plan_error{errc::invalid_field}, name);
      if (!names.insert(name).second)
        return at_field(plan_error{errc::duplicate_name}, name);
      auto reader = meta::property_reader::bind(plans_.registry, type, property.name());
      if (!reader)
        return at_field(plan_error{reader.error()}, name);
      auto child = compile(reader->value_type(), depth + 1);
      if (!child)
        return at_field(std::move(child).error(), name);
      plans_.nodes[index].fields.push_back({base::string{name}, std::move(*reader), *child});
    }
    return index;
  }

private:
  detail::plan_set_data& plans_;
  base::map<std::uint64_t, std::size_t> indices_{};
};

result<core::value, plan_error> capture_node(const detail::plan_set_data& plans, std::size_t index,
                                             const meta::any_ref& source, std::size_t depth,
                                             capture_limits& budget) {
  if (!source)
    return failure(errc::invalid_field);
  const auto& node = plans.nodes[index];
  if (node.scalar)
    return node.scalar(source);
  base::vector<core::record_field> fields;
  if (!node.fields.empty() && depth >= budget.max_depth)
    return at_field(plan_error{errc::recursion_limit}, node.fields.front().name);
  if (node.fields.size() > budget.max_nodes)
    return failure(std::make_error_code(std::errc::value_too_large));
  // 先为所有直属字段预留节点，避免在预算不足时执行用户 getter。
  budget.max_nodes -= node.fields.size();
  fields.reserve(node.fields.size());
  for (const auto& field : node.fields) {
    meta::any owned;
    meta::any_ref child;
    if (field.reader.can_borrow()) {
      child = field.reader.borrow(source);
    } else {
      owned = field.reader.read(source);
      child = std::as_const(owned).ref();
    }
    auto value = capture_node(plans, field.child, child, depth + 1, budget);
    if (!value)
      return at_field(std::move(value).error(), field.name);
    fields.push_back({field.name, std::move(*value)});
  }
  auto value = core::value::record(node.guid, fields);
  if (!value)
    return failure(value.error());
  return std::move(*value);
}

} // namespace

error plan_set_builder::add_root(meta::type type) {
  if (!registry_.owns(type))
    return errc::invalid_type;
  if (std::ranges::none_of(roots_, [&](const meta::type& root) { return root.id() == type.id(); }))
    roots_.push_back(std::move(type));
  return {};
}

result<plan_set_ref, plan_error> plan_set_builder::build() const {
  if (!registry_)
    return failure(errc::invalid_argument);
  auto plans = std::make_shared<detail::plan_set_data>();
  plans->registry = registry_;
  plan_compiler compiler{*plans};
  for (const auto& root : roots_) {
    auto index = compiler.compile(root, 1);
    if (!index)
      return unexpected{std::move(index).error()};
    plans->roots.emplace(root.id().value(), *index);
  }
  return plan_set_ref{std::move(plans)};
}

result<core::value, plan_error> plan_set_ref::capture(const meta::any_ref& root,
                                                      capture_limits limits) const {
  if (!data_ || !root || !data_->registry.owns(root.get_type()))
    return failure(errc::invalid_type);
  const auto node = data_->roots.find(root.get_type().id().value());
  if (node == data_->roots.end())
    return failure(errc::not_found);
  if (limits.max_depth > 256)
    return failure(errc::invalid_argument);
  if (!limits.max_depth)
    return failure(errc::recursion_limit);
  if (!limits.max_nodes)
    return failure(std::make_error_code(std::errc::value_too_large));
  --limits.max_nodes;
  return capture_node(*data_, node->second, root, 1, limits);
}

} // namespace caors::serialization
