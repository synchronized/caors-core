// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/tuple.h"
#include "caors/serialization/codec_ops.h"
#include "detail/internal.h"
#include "detail/value_access.h"

namespace caors::serialization {
namespace {
template <meta::cap::access A> meta::cap::tuple_view<A> bind_positions(const meta::any_ref& host) {
  const auto kind = host.get_type().kind();
  if (kind != meta::type_kind::tuple && kind != meta::type_kind::pair)
    return {};
  auto positions = host.capability<meta::cap::tuple, A>();
  if (!positions || (kind == meta::type_kind::pair && positions->size() != 2))
    return {};
  return *positions;
}

error write_positions(const context& ctx, field_writer& out, const meta::any_ref& host) {
  auto positions = bind_positions<meta::cap::access::read_only>(host);
  if (!positions)
    return errc::unsupported;
  const auto count = positions.size();
  if (auto status = out.begin_array(count))
    return status;
  for (std::size_t i = 0; i < count; ++i) {
    if (auto status = out.begin_element(i))
      return status;
    auto element = positions.at(i);
    if (!element)
      return errc::unsupported;
    context nested{};
    if (auto status = ctx.enter_nested_value(nested))
      return status;
    if (auto status = detail::write_serialized_value(out, element, nested))
      return status;
    if (auto status = out.end_element())
      return status;
  }
  return out.end_array();
}

error read_positions(const context& ctx, field_reader& in, const meta::any_ref& host) {
  auto positions = bind_positions<meta::cap::access::read_write>(host);
  if (!positions)
    return errc::unsupported;
  std::size_t count{};
  if (auto status = in.begin_array(count))
    return status;
  if (count != positions.size())
    return errc::invalid_argument;

  // 可整体赋值时先解码临时对象。直接借用时先检查所有位置，避免在只读元素前留下部分写入。
  any candidate;
  if (host.assignable())
    candidate = detail::construct_value(host.get_type(), ctx, ctx.state.construction.site,
                                        ctx.state.construction.index);
  if (candidate)
    positions = bind_positions<meta::cap::access::read_write>(candidate.ref());
  if (!positions || positions.size() != count)
    return errc::invalid_field;
  if (!candidate) {
    for (std::size_t i = 0; i < count; ++i)
      if (!positions.at(i).writable())
        return errc::invalid_field;
  }
  for (std::size_t i = 0; i < count; ++i) {
    if (auto status = in.begin_element(i))
      return status;
    auto element = positions.at(i);
    if (!element.writable())
      return errc::invalid_field;
    context nested{};
    if (auto status = ctx.enter_nested_value(nested))
      return status;
    if (auto status = detail::read_serialized_value(in, element, nested))
      return status;
    if (auto status = in.end_element())
      return status;
  }
  if (auto status = in.end_array())
    return status;
  if (candidate && !host.try_set(candidate))
    return errc::invalid_field;
  return {};
}

value_result capture_positions(const context& ctx, const meta::any_ref& host) {
  auto positions = bind_positions<meta::cap::access::read_only>(host);
  if (!positions)
    return unexpected{error{errc::unsupported}};
  vector<core::sequence_element> elements;
  const auto count = positions.size();
  elements.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    context nested{};
    if (auto status = ctx.enter_nested_value(nested))
      return unexpected{status};
    auto value = detail::make_serialized_value(positions.at(i), nested);
    if (!value)
      return unexpected{value.error()};
    elements.push_back({{}, *std::move(value)});
  }
  return core::value::sequence(core::sequence_mode::positional, elements);
}
} // namespace

codec_ops positional_codec() noexcept {
  return {
      .write_ref = &write_positions, .read = &read_positions, .make_value_ref = &capture_positions};
}

} // namespace caors::serialization
