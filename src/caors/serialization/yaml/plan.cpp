// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/yaml/plan.h"
#include "../plan/plan_set_data.h"
#include "syntax.h"

namespace caors::serialization {

result<caors::string, plan_error> yaml::encode(const plan& compiled, meta::const_any_ref host,
                                               execution_options options) {
  const serialization::detail::diagnostic_context context{compiled.root_type(), plan_phase::encode};
  const auto& format = serialization::detail::format_plan::for_root(compiled);
  auto v = compiled.capture(host, options);
  if (!v)
    return context.fail(std::move(v).error());
  auto text = yaml::encode_block(format.schema, *v, serialization::detail::format_limits(options));
  if (!text)
    return context.fail(text.error().cause);
  return caors::string(std::move(*text), options.result_resource);
}

result<std::unique_ptr<reader>, plan_error>
yaml::open_reader(const plan& compiled, std::string_view text, execution_options options) {
  const serialization::detail::diagnostic_context context{compiled.root_type(), plan_phase::decode};
  if (text.size() > options.max_bytes)
    return context.fail(std::make_error_code(std::errc::value_too_large));
  if (!options.max_depth)
    return context.fail(errc::recursion_limit);
  if (options.max_depth > 256)
    return context.fail(errc::invalid_argument);
  const auto& format = serialization::detail::format_plan::for_root(compiled);
  serialization::detail::decode_segments path;
  yaml::detail::node tree;
  auto v = yaml::detail::decode_tree(format.schema, text,
                                     serialization::detail::format_limits(options), tree, {&path});
  if (!v)
    return context.fail(
        plan_error{.cause = v.error().cause, .path = std::move(path), .offset = v.error().offset});
  return serialization::detail::format_plan::document(std::move(*v));
}

result<void, plan_error> yaml::restore_into(const plan& compiled, const meta::any_ref& host,
                                            std::string_view text, execution_options options) {
  auto temporary = options;
  temporary.result_resource = options.scratch_resource;
  auto input = yaml::open_reader(compiled, text, temporary);
  if (!input)
    return unexpected{std::move(input).error()};
  return compiled.restore_into(host, (*input)->root(), options);
}

} // namespace caors::serialization
