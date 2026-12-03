// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method_record.h"

#include <optional>
#include <utility>

namespace caors::meta::detail {
invoke_result method_set_record::invoke(const void* object, bool mutable_object,
                                        std::span<const argument> arguments,
                                        argument_match_options options,
                                        const meta::type& owner) const {
  const method_invocation_resolution result =
      match_invocable(arguments, options, object, mutable_object);
  if (result.kind == method_match_kind::ambiguous || !result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  return result.method->invoke(object, mutable_object, arguments, options, owner);
}

invoke_result method_set_record::invoke(const void* object, bool mutable_object,
                                        std::span<const named_argument> arguments,
                                        argument_match_options options,
                                        const meta::type& owner) const {
  const method_invocation_resolution result =
      match_invocable(arguments, options, object, mutable_object);
  if (result.kind == method_match_kind::ambiguous || !result.matched()) {
    return invoke_result::failed(result.failure_reason);
  }
  return result.method->invoke(object, mutable_object, arguments, options, owner);
}

} // namespace caors::meta::detail
