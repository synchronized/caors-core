// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method/data.h"
#include "caors/meta/detail/temporary_memory.h"

namespace caors::meta::detail {

namespace {
// 转换值先于其借用视图构造、后于视图销毁。精确位置调用直接使用调用方的 span。
struct call_frame {
  explicit call_frame(memory::memory_resource* resource)
      : owners(memory::allocator<any>{resource}), arguments(memory::allocator<argument>{resource}) {
  }
  caors::containers::vector<any> owners;
  caors::containers::vector<argument> arguments;
};

} // namespace

bool method_data::add_default_argument(any value) {
  if (!value || default_arguments.size() >= parameter_count()) {
    return false;
  }

  const std::size_t parameter_index = parameter_count() - default_arguments.size() - 1U;
  const std::optional<meta::type> parameter_type = get_parameter_type(parameter_index);
  if (!parameter_type.has_value() || !*parameter_type ||
      parameter_type->id() != value.get_type().id() || parameter_type->size() != value.size() ||
      parameter_type->alignment() != value.alignment()) {
    return false;
  }

  // 存储随声明移交，使用签名的静态原生描述，避免借用默认值来源的注册表。
  value.type_ = *parameter_type;
  default_arguments.push_back(std::move(value));
  return true;
}

bool method_data::add_parameter_name(string_name parameter_name) {
  if (!parameter_name || parameter_names.size() >= parameter_count()) {
    return false;
  }

  for (string_name existing : parameter_names) {
    if (existing == parameter_name) {
      return false;
    }
  }

  parameter_names.push_back(parameter_name);
  return true;
}

template <typename Arg>
invoke_result method_data::invoke_impl(const void* object, bool mutable_object,
                                         std::span<const Arg> arguments,
                                         argument_resolution_options options) const {
  if (!valid())
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  if (signature().owner) {
    if (!object)
      return invoke_result::failed(invoke_failure_reason::invalid_object);
    if (!signature().const_method && !mutable_object)
      return invoke_result::failed(invoke_failure_reason::const_violation);
  }

  if constexpr (std::is_same_v<Arg, argument>) {
    if (ops->rank(arguments, {}) == argument_match_rank::exact)
      return invoke_exact(options.context, object, arguments);
  }

  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  call_frame frame{scratch.resource()};
  std::span<const argument> ordered;
  if constexpr (std::is_same_v<Arg, named_argument>) {
    frame.arguments = normalize_named_arguments(arguments, options);
    if (frame.arguments.empty())
      return invoke_result::failed(invoke_failure_reason::argument_mismatch);
    ordered = frame.arguments;
  } else if (arguments.size() == parameter_count()) {
    ordered = arguments;
  } else {
    frame.arguments = complete_positional_arguments(arguments, options);
    if (frame.arguments.empty())
      return invoke_result::failed(invoke_failure_reason::argument_mismatch);
    ordered = frame.arguments;
  }

  if (ops->rank(ordered, {}) != argument_match_rank::exact) {
    frame.arguments = ops->prepare(ordered, frame.owners, options);
    if (frame.arguments.size() != parameter_count() || frame.arguments.empty())
      return invoke_result::failed(invoke_failure_reason::argument_mismatch);
    ordered = frame.arguments;
  }

  const auto kind = signature().return_kind;
  if (!frame.owners.empty() &&
      (kind == invoke_result_kind::reference || kind == invoke_result_kind::const_reference))
    return invoke_result::failed(invoke_failure_reason::unsupported_return_value);
  return invoke_exact(options.context, object, ordered);
}

invoke_result method_data::invoke(const void* object, bool mutable_object,
                                    std::span<const argument> arguments,
                                    argument_resolution_options options) const {
  return invoke_impl(object, mutable_object, arguments, options);
}

invoke_result method_data::invoke(const void* object, bool mutable_object,
                                    std::span<const named_argument> arguments,
                                    argument_resolution_options options) const {
  return invoke_impl(object, mutable_object, arguments, options);
}

argument_match_rank method_data::match_rank(std::span<const named_argument> arguments,
                                              argument_resolution_options options) const noexcept {
  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  caors::containers::vector<argument> completed = normalize_named_arguments(arguments, options);
  return !completed.empty() ? ops->rank(completed, options) : argument_match_rank::none;
}

argument_match_rank method_data::match_rank(std::span<const argument> arguments,
                                              argument_resolution_options options) const noexcept {
  if (!valid())
    return argument_match_rank::none;
  if (arguments.size() == parameter_count() &&
      options.conversion_policy == argument_conversion_policy::exact_only &&
      !options.allow_custom_conversions)
    return ops->rank(arguments, options);
  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  if (arguments.size() == parameter_count())
    return ops->rank(arguments, options);
  caors::containers::vector<argument> completed = complete_positional_arguments(arguments, options);
  return !completed.empty() ? ops->rank(completed, options) : argument_match_rank::none;
}

argument method_data::default_argument_for_parameter(std::size_t parameter_index,
                                                       const registry* context) const {
  const std::size_t count = parameter_count();
  if (parameter_index >= count || count - parameter_index > default_arguments.size()) {
    return {};
  }

  const std::size_t default_index = count - parameter_index - 1U;
  const auto type = get_parameter_type(parameter_index, context);
  if (!type)
    return {};
  return argument::from(
      any_ref_access::from_erased(*type, default_arguments[default_index].data()));
}

caors::containers::vector<argument>
method_data::complete_positional_arguments(std::span<const argument> arguments,
                                           argument_resolution_options options) const {
  if (!options.allow_default_arguments || arguments.size() >= parameter_count()) {
    return {};
  }

  const std::size_t missing_count = parameter_count() - arguments.size();
  if (missing_count > default_arguments.size()) {
    return {};
  }

  caors::containers::vector<argument> completed{
      memory::allocator<argument>{options.scratch_resource}};
  completed.reserve(parameter_count());
  for (const argument& value : arguments) {
    completed.push_back(value);
  }

  for (std::size_t index = arguments.size(); index < parameter_count(); ++index) {
    completed.push_back(default_argument_for_parameter(index, options.context));
  }

  return completed;
}

caors::containers::vector<argument>
method_data::normalize_named_arguments(std::span<const named_argument> arguments,
                                       argument_resolution_options options) const {
  if (!options.allow_named_arguments || parameter_count() == 0 ||
      arguments.size() > parameter_count()) {
    return {};
  }

  caors::containers::vector<argument> completed{
      memory::allocator<argument>{options.scratch_resource}};
  completed.reserve(parameter_count());
  caors::containers::vector<bool> assigned(parameter_count(), false,
                                           memory::allocator<bool>{options.scratch_resource});
  for (std::size_t index = 0; index < parameter_count(); ++index) {
    completed.push_back({});
  }

  for (const named_argument& input : arguments) {
    if (!input) {
      return {};
    }

    bool found = false;
    for (std::size_t index = 0; index < parameter_count(); ++index) {
      if (get_parameter_name(index) != input.name) {
        continue;
      }

      if (assigned[index]) {
        return {};
      }

      completed[index] = input.value;
      assigned[index] = true;
      found = true;
      break;
    }

    if (!found) {
      return {};
    }
  }

  for (std::size_t index = 0; index < parameter_count(); ++index) {
    if (assigned[index]) {
      continue;
    }

    if (!options.allow_default_arguments) {
      return {};
    }
    completed[index] = default_argument_for_parameter(index, options.context);
    if (!completed[index])
      return {};
  }

  return completed;
}

} // namespace caors::meta::detail
