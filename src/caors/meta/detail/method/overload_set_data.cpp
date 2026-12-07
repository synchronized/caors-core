// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method/overload_set_data.h"

#include "caors/containers/small_vector.h"
#include "caors/meta/detail/temporary_memory.h"
#include <utility>

namespace caors::meta::detail {
namespace {
[[nodiscard]] constexpr method_match_kind
method_match_kind_from_rank(argument_match_rank rank) noexcept {
  switch (rank) {
  case argument_match_rank::exact:
    return method_match_kind::exact;
  case argument_match_rank::conversion:
    return method_match_kind::conversion;
  case argument_match_rank::none:
  default:
    return method_match_kind::none;
  }
}

using signature = std::span<const parameter_descriptor>;

parameter_descriptor supplied_parameter(const method_data&, signature parameters,
                                        std::size_t index, const argument&) {
  return parameters[index];
}

parameter_descriptor supplied_parameter(const method_data& method, signature parameters,
                                        std::size_t, const named_argument& argument) {
  for (std::size_t i = 0; i < parameters.size(); ++i)
    if (method.get_parameter_name(i) == argument.name)
      return parameters[i];
  return {};
}

bool prefers_reference(parameter_descriptor left, parameter_descriptor right) {
  return left.native == right.native && right.mode == parameter_mode::const_reference &&
         (left.mode == parameter_mode::mutable_reference ||
          left.mode == parameter_mode::rvalue_reference);
}

template <typename Arg>
bool preferred(const method_data& left, const method_data& right, std::span<const Arg> args,
               bool mutable_host) {
  bool better = false;
  if (mutable_host && left.signature().owner && right.signature().owner) {
    if (left.signature().const_method && !right.signature().const_method)
      return false;
    better = !left.signature().const_method && right.signature().const_method;
  }
  const auto lhs = left.signature().parameters;
  const auto rhs = right.signature().parameters;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto a = supplied_parameter(left, lhs, i, args[i]);
    const auto b = supplied_parameter(right, rhs, i, args[i]);
    if (prefers_reference(b, a))
      return false;
    better |= prefers_reference(a, b);
  }
  return better;
}
} // namespace

template <typename Arg>
method_resolution overload_set_data::select(std::span<const Arg> args,
                                            argument_resolution_options options,
                                            host_access host) const {
  auto host_error = [host](const method_data& method) {
    if (method.signature().owner) {
      if (host == host_access::absent)
        return invoke_failure_reason::invalid_object;
      if (host == host_access::read_only && !method.signature().const_method)
        return invoke_failure_reason::const_violation;
    }
    return invoke_failure_reason::none;
  };

  if (const auto* only = single()) {
    const auto rank = only->match_rank(args, options);
    if (rank == argument_match_rank::none)
      return {};
    const auto failure = host_error(*only);
    if (failure != invoke_failure_reason::none)
      return {nullptr, method_match_kind::none, failure};
    return {only, method_match_kind_from_rank(rank), invoke_failure_reason::none};
  }

  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  containers::small_vector<const method_data*, 4> candidates{*scratch.resource()};
  auto best = argument_match_rank::none;
  auto failure = invoke_failure_reason::argument_mismatch;
  for (const auto& method : overloads_) {
    const auto rank = method.match_rank(args, options);
    if (rank == argument_match_rank::none || rank < best)
      continue;
    const auto host_failure = host_error(method);
    if (host_failure != invoke_failure_reason::none) {
      failure = host_failure;
      continue;
    }
    if (rank > best) {
      candidates.clear();
      best = rank;
    }
    candidates.push_back(&method);
  }
  if (candidates.empty())
    return {nullptr, method_match_kind::none, failure};

  // 能胜过全体的候选一旦出现就不会被替换。第二遍确认，避免把交叉优势或并列误判为胜出。
  const bool mutable_host = host == host_access::read_write;
  const auto* winner = candidates.front();
  for (const auto* other : candidates) {
    if (other != winner && preferred(*other, *winner, args, mutable_host))
      winner = other;
  }
  for (const auto* other : candidates) {
    if (other != winner && !preferred(*winner, *other, args, mutable_host))
      return {nullptr, method_match_kind::ambiguous, invoke_failure_reason::ambiguous_overload};
  }
  return {winner, method_match_kind_from_rank(best), invoke_failure_reason::none};
}

method_resolution overload_set_data::match(std::span<const argument> arguments,
                                           argument_resolution_options options,
                                           host_access host) const {
  return select(arguments, options, host);
}

method_resolution overload_set_data::match(std::span<const named_argument> arguments,
                                           argument_resolution_options options,
                                           host_access host) const {
  return select(arguments, options, host);
}

invoke_result overload_set_data::invoke(const void* object, bool mutable_object,
                                        std::span<const argument> arguments,
                                        argument_resolution_options options) const {
  const auto host = !object ? host_access::absent
                            : (mutable_object ? host_access::read_write : host_access::read_only);
  const auto result = match(arguments, options, host);
  if (!result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  const auto kind = result.method->signature().return_kind;
  if (!options.allow_reference &&
      (kind == invoke_result_kind::reference || kind == invoke_result_kind::const_reference))
    return invoke_result::failed(invoke_failure_reason::unsupported_return_value);
  if (result.kind == method_match_kind::exact &&
      arguments.size() == result.method->parameter_count())
    return result.method->invoke_exact(options.context, object, arguments);
  return result.method->invoke(object, mutable_object, arguments, options);
}

invoke_result overload_set_data::invoke(const void* object, bool mutable_object,
                                        std::span<const named_argument> arguments,
                                        argument_resolution_options options) const {
  const auto host = !object ? host_access::absent
                            : (mutable_object ? host_access::read_write : host_access::read_only);
  const auto result = match(arguments, options, host);
  if (!result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  return result.method->invoke(object, mutable_object, arguments, options);
}

} // namespace caors::meta::detail
