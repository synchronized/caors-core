// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method/method_record.h"
#include "caors/meta/detail/temporary_memory.h"

namespace caors::meta::detail {

namespace {
// 转换值先于其借用视图构造、后于视图销毁。精确位置调用直接使用调用方的 span。
struct call_frame {
  explicit call_frame(caors::memory_resource* resource)
      : owners(0, caors::allocator<any>{resource}),
        arguments(0, caors::allocator<argument>{resource}) {}
  caors::vector<any> owners;
  caors::vector<argument> arguments;
};

} // namespace

error method_record::add_default_argument(any value) {
  return ensure_details().parameters.add_default(signature(), std::move(value));
}

error method_record::add_parameter_name(string_name parameter_name) {
  return ensure_details().parameters.add_name(signature(), parameter_name);
}

template <typename Arg>
invoke_result method_record::invoke_impl(const void* object, bool mutable_object,
                                         std::span<const Arg> arguments,
                                         argument_resolution_options options) const {
  if (!valid())
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  if (signature().is_member) {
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
  auto ordered = parameters().bind(signature(), arguments, frame.arguments, options);
  if (!ordered)
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  if (ops->rank(*ordered, {}) != argument_match_rank::exact) {
    frame.arguments = ops->prepare(*ordered, frame.owners, options);
    if (frame.arguments.size() != parameter_count())
      return invoke_result::failed(invoke_failure_reason::argument_mismatch);
    ordered = std::span<const argument>{frame.arguments};
  }

  const auto kind = signature().return_kind;
  if (!frame.owners.empty() &&
      (kind == invoke_result_kind::reference || kind == invoke_result_kind::const_reference))
    return invoke_result::failed(invoke_failure_reason::unsupported_return_value);
  return invoke_exact(options.context, object, *ordered);
}

invoke_result method_record::invoke(const void* object, bool mutable_object,
                                    std::span<const argument> arguments,
                                    argument_resolution_options options) const {
  return invoke_impl(object, mutable_object, arguments, options);
}

invoke_result method_record::invoke(const void* object, bool mutable_object,
                                    std::span<const named_argument> arguments,
                                    argument_resolution_options options) const {
  return invoke_impl(object, mutable_object, arguments, options);
}

namespace {
template <typename Arg>
argument_match_rank rank_bound_arguments(const method_record& method, std::span<const Arg> arguments,
                                         argument_resolution_options options) {
  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  caors::vector<argument> storage(0, caors::allocator<argument>{scratch.resource()});
  const auto ordered = method.parameters().bind(method.signature(), arguments, storage, options);
  return ordered ? method.ops->rank(*ordered, options) : argument_match_rank::none;
}
} // namespace

argument_match_rank method_record::match_rank(std::span<const named_argument> arguments,
                                            argument_resolution_options options) const {
  return valid() ? rank_bound_arguments(*this, arguments, options) : argument_match_rank::none;
}

argument_match_rank method_record::match_rank(std::span<const argument> arguments,
                                            argument_resolution_options options) const {
  if (!valid())
    return argument_match_rank::none;
  if (arguments.size() == parameter_count() &&
      options.conversion_policy == argument_conversion_policy::exact_only &&
      !options.allow_custom_conversions)
    return ops->rank(arguments, options);
  return rank_bound_arguments(*this, arguments, options);
}

} // namespace caors::meta::detail
