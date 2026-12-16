// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/method/parameters.h"

#include <algorithm>

namespace caors::meta::detail {

error method_parameters::add_default(const method_signature& signature, any&& value) {
  const auto count = signature.parameters.size();
  if (!value || defaults_.size() >= count)
    return registration_errc::invalid_field;
  const auto type = signature.parameter_type(count - defaults_.size() - 1);
  if (!type || type->id() != value.get_type().id() || type->size() != value.size() ||
      type->alignment() != value.alignment())
    return registration_errc::invalid_field;

  // 默认值归登记记录所有，其原生描述不能借用提供默认值的注册代。
  value.type_ = *type;
  defaults_.push_back(std::move(value));
  return {};
}

error method_parameters::add_name(const method_signature& signature, string_name name) {
  if (!name || names_.size() >= signature.parameters.size() || find_name(name))
    return registration_errc::invalid_field;
  names_.push_back(name);
  return {};
}

std::optional<std::size_t> method_parameters::find_name(string_name name) const noexcept {
  const auto it = std::ranges::find(names_, name);
  if (it == names_.end())
    return std::nullopt;
  return static_cast<std::size_t>(it - names_.begin());
}

argument method_parameters::borrow_default(const method_signature& signature, std::size_t index,
                                           const registry* context) const {
  const auto from_end = signature.parameters.size() - index;
  if (from_end > defaults_.size())
    return {};
  const auto type = signature.parameter_type(index, context);
  return type ? argument::from(any_ref_access::from_erased(*type, defaults_[from_end - 1].data()))
              : argument{};
}

std::optional<std::span<const argument>>
method_parameters::bind(const method_signature& signature, std::span<const argument> input,
                        caors::vector<argument>& ordered,
                        argument_resolution_options options) const {
  const auto count = signature.parameters.size();
  if (input.size() == count)
    return input;
  if (!options.allow_default_arguments || input.size() > count ||
      count - input.size() > defaults_.size())
    return std::nullopt;
  ordered.reserve(count);
  ordered.assign(input.begin(), input.end());
  for (auto i = input.size(); i < count; ++i) {
    auto value = borrow_default(signature, i, options.context);
    if (!value)
      return std::nullopt;
    ordered.push_back(value);
  }
  return std::span<const argument>{ordered};
}

std::optional<std::span<const argument>>
method_parameters::bind(const method_signature& signature, std::span<const named_argument> input,
                        caors::vector<argument>& ordered,
                        argument_resolution_options options) const {
  const auto count = signature.parameters.size();
  if (!options.allow_named_arguments || count == 0 || input.size() > count)
    return std::nullopt;
  ordered.assign(count, argument{});
  for (const auto& entry : input) {
    const auto i = find_name(entry.name);
    if (!entry || !i || ordered[*i])
      return std::nullopt;
    ordered[*i] = entry.value;
  }
  for (std::size_t i = 0; i < count; ++i) {
    if (ordered[i])
      continue;
    if (!options.allow_default_arguments)
      return std::nullopt;
    ordered[i] = borrow_default(signature, i, options.context);
    if (!ordered[i])
      return std::nullopt;
  }
  return std::span<const argument>{ordered};
}

} // namespace caors::meta::detail
