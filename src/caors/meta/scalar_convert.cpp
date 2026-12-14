// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/value_ref.h"

#include "caors/data/numeric.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/value/detail/any_construction.h"

namespace caors::meta {
namespace {

template <typename Result, typename F>
result<Result> visit_number(const cap::scalar_ops& ops, F&& visit) {
  switch (ops.kind) {
  case cap::scalar_kind::signed_integer:
    return visit.template operator()<std::int64_t>();
  case cap::scalar_kind::unsigned_integer:
    return visit.template operator()<std::uint64_t>();
  case cap::scalar_kind::floating_point:
    return ops.holds<float>() ? visit.template operator()<float>()
                              : visit.template operator()<double>();
  default:
    return unexpected{error{registration_errc::invalid_type}};
  }
}

template <typename T>
result<any> make_candidate(type native, const cap::binding<cap::scalar>& binding,
                           const caors::value& input, caors::memory::memory_resource* resource) {
  auto number = caors::numeric_cast<T>(input);
  if (!number)
    return unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  const auto& ops = binding.ops;
  if constexpr (std::same_as<T, std::int64_t>) {
    if (ops.accept_i64 && !ops.accept_i64(*number))
      return unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  } else if constexpr (std::same_as<T, std::uint64_t>) {
    if (ops.accept_u64 && !ops.accept_u64(*number))
      return unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  }

  if (binding.data.construct) {
    if (native.id() != binding.data.native_id)
      return unexpected{error{registration_errc::invalid_type}};
    return detail::any_construction::construct_at(native, resource, [&](void* storage) {
      return binding.data.construct(storage, cap::scalar_value{*number});
    });
  }
  auto write = ops.writer<T>();
  if (!write)
    return unexpected{error{registration_errc::unsupported}};
  auto candidate = make_any(std::allocator_arg, resource, native);
  if (!candidate)
    return unexpected{error{registration_errc::unsupported}};
  if (!write(candidate.data(), *number))
    return unexpected{error{registration_errc::invalid_argument}};
  return candidate;
}

} // namespace

result<void> scalar_convert(const value_ref& target, const const_any_ref& source,
                            caors::memory::memory_resource* resource) {
  if (!source || !target.writable())
    return unexpected{error{registration_errc::invalid_field}};
  const auto native = target.get_type();
  const auto* from = cap::detail::selected_binding<cap::scalar>(source.get_type());
  const auto* to = cap::detail::selected_binding<cap::scalar>(native);
  if (!from || !to)
    return unexpected{error{registration_errc::unsupported}};
  auto input = visit_number<caors::value>(from->ops, [&]<typename T>() -> result<caors::value> {
    auto read = from->ops.reader<T>();
    T number{};
    if (!read || !read(source.data(), number))
      return unexpected{error{registration_errc::invalid_argument}};
    return caors::value{number};
  });
  if (!input)
    return unexpected{input.error()};
  auto candidate = visit_number<any>(
      to->ops, [&]<typename T>() { return make_candidate<T>(native, *to, *input, resource); });
  if (!candidate)
    return unexpected{candidate.error()};
  return target.set(std::move(*candidate));
}

} // namespace caors::meta
