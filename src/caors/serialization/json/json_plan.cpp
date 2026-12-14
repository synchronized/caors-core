// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../detail/guided_decode.h"
#include "../plan/plan_set_data.h"
#include "caors/serialization/json.h"
#include "caors/serialization/json/field_reader.h"
#include "caors/serialization/json/writer.h"

namespace caors::serialization {

result<containers::string, plan_error> json::encode(const plan& compiled, meta::const_any_ref host,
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
    return containers::string{std::move(*text), memory::allocator<char>{options.result_resource}};
  }
  containers::string result{memory::allocator<char>{options.result_resource}};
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
    if (auto status = input.validate(); status.failed())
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
