// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method_record.h"

#include "caors/base/small_vector.h"
#include <utility>

namespace caors::meta::detail {
namespace {
using signature = std::span<const parameter_descriptor>;

parameter_descriptor supplied_parameter(const method_record&, signature parameters,
                                        std::size_t index, const argument&) {
  return parameters[index];
}

parameter_descriptor supplied_parameter(const method_record& method, signature parameters,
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
bool preferred(const method_record& left, const method_record& right, std::span<const Arg> args,
               bool mutable_host) {
  bool better = false;
  if (mutable_host && left.get_owner_type() && right.get_owner_type()) {
    if (left.const_method() && !right.const_method())
      return false;
    better = !left.const_method() && right.const_method();
  }
  const auto lhs = left.parameters();
  const auto rhs = right.parameters();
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
method_resolution method_set_record::select(std::span<const Arg> args,
                                            argument_match_options options,
                                            host_access host) const {
  temporary_memory_scope scratch{options.scratch_resource};
  options.scratch_resource = scratch.resource();
  base::small_vector<const method_record*, 4> candidates{*scratch.resource()};
  auto best = argument_match_rank::none;
  auto failure = invoke_failure_reason::argument_mismatch;
  for (const auto& method : overloads_) {
    const auto rank = method.match_rank(args, options);
    if (rank == argument_match_rank::none || rank < best)
      continue;
    if (host != host_access::unspecified && method.get_owner_type()) {
      if (host == host_access::absent) {
        failure = invoke_failure_reason::invalid_object;
        continue;
      }
      if (host == host_access::read_only && !method.const_method()) {
        failure = invoke_failure_reason::const_violation;
        continue;
      }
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

method_resolution method_set_record::match(std::span<const argument> arguments,
                                           argument_match_options options) const {
  return select(arguments, options, host_access::unspecified);
}

method_resolution method_set_record::match(std::span<const named_argument> arguments,
                                           argument_match_options options) const {
  return select(arguments, options, host_access::unspecified);
}

invoke_result method_set_record::invoke(const void* object, bool mutable_object,
                                        std::span<const argument> arguments,
                                        argument_match_options options,
                                        const meta::type& owner) const {
  const auto host = !object ? host_access::absent
                            : (mutable_object ? host_access::read_write : host_access::read_only);
  const auto result = select(arguments, options, host);
  if (!result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  return result.method->invoke(object, mutable_object, arguments, options, owner);
}

invoke_result method_set_record::invoke(const void* object, bool mutable_object,
                                        std::span<const named_argument> arguments,
                                        argument_match_options options,
                                        const meta::type& owner) const {
  const auto host = !object ? host_access::absent
                            : (mutable_object ? host_access::read_write : host_access::read_only);
  const auto result = select(arguments, options, host);
  if (!result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  return result.method->invoke(object, mutable_object, arguments, options, owner);
}

} // namespace caors::meta::detail
