// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/method.h"

#include "caors/meta/detail/method/overload_set_data.h"
#include "caors/meta/detail/method_access.h"
#include "caors/meta/detail/type_access.h"
#include "detail/member_address.h"

#include "detail/registry_state.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace {

const argument& parameter_of(const argument& value) noexcept { return value; }
const argument& parameter_of(const named_argument& value) noexcept { return value.value; }

template <typename Arg>
bool arguments_in_context(const meta::type& owner, std::span<const Arg> args) noexcept {
  const auto* registry = detail::type_access::registry_of(owner);
  if (!registry || !registry->frozen())
    return true;
  for (const auto& item : args)
    if (detail::type_access::registry_of(parameter_of(item).get_type()) != registry)
      return false;
  return true;
}

template <typename Record, typename Arg, cap::access A>
invoke_result invoke_member(const Record* record, const meta::type& owner,
                            const detail::member_path* path, basic_any_ref<A> host,
                            std::span<const Arg> args, argument_match_options options,
                            bool allow_reference = true) {
  if (!record)
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  const void* address;
  if (path && host && host.get_type().id() == path->host &&
      detail::type_access::registry_of(host.get_type()) ==
          detail::type_access::registry_of(owner)) {
    if (!path->castable)
      return invoke_result::failed(invoke_failure_reason::invalid_object);
    address = host.data();
    const auto* state = detail::registry_access::state(*detail::type_access::registry_of(owner));
    for (const auto& cast : state->cast_path(*path))
      address = cast.const_upcast(address);
  } else {
    address = detail::member_address(owner, host);
  }
  if (!address)
    return invoke_result::failed(invoke_failure_reason::invalid_object);
  if (!arguments_in_context(owner, args))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return record->invoke(address, host.writable(), args,
                        {options, detail::type_access::registry_of(owner), allow_reference});
}
} // namespace

invoke_result invoke_result::value(any value) {
  if (!value) {
    return failed();
  }

  invoke_result result{};
  result.kind_ = invoke_result_kind::value;
  result.value_ = std::move(value);
  return result;
}

invoke_result invoke_result::reference(any_ref ref) noexcept {
  if (!ref) {
    return failed();
  }

  invoke_result result{};
  result.kind_ = invoke_result_kind::reference;
  result.ref_ = ref;
  return result;
}

invoke_result invoke_result::reference(const_any_ref ref) noexcept {
  if (!ref) {
    return failed();
  }

  invoke_result result{};
  result.kind_ = invoke_result_kind::const_reference;
  result.ref_ = ref;
  return result;
}

method::method(const detail::method_data* method, meta::type owner,
               const detail::member_path* path) noexcept
    : owner_(std::move(owner)), path_(path), method_(method) {}

bool method::valid() const noexcept { return method_ != nullptr && method_->valid(); }

base::string_name method::name() const noexcept {
  const detail::method_data* method = info();
  return method != nullptr ? method->name : base::string_name{};
}

meta::type method::get_owner_type() const noexcept {
  const detail::method_data* method = info();
  return method != nullptr ? method->get_owner_type(detail::type_access::registry_of(owner_))
                           : meta::type{};
}

meta::type method::get_return_type() const noexcept {
  const detail::method_data* method = info();
  return method != nullptr ? method->get_return_type(detail::type_access::registry_of(owner_))
                           : meta::type{};
}

invoke_result_kind method::return_kind() const noexcept {
  const auto* record = info();
  return record ? record->signature().return_kind : invoke_result_kind::failed;
}

std::span<const parameter_descriptor> method::parameters() const noexcept {
  const auto* record = info();
  return record ? record->signature().parameters : std::span<const parameter_descriptor>{};
}

std::size_t method::parameter_count() const noexcept { return parameters().size(); }

std::optional<meta::type> method::get_parameter_type(std::size_t index) const noexcept {
  const detail::method_data* method = info();
  return method != nullptr
             ? method->get_parameter_type(index, detail::type_access::registry_of(owner_))
             : std::nullopt;
}

base::string_name method::get_parameter_name(std::size_t index) const noexcept {
  const detail::method_data* method = info();
  return method != nullptr ? method->get_parameter_name(index) : base::string_name{};
}

bool method::const_method() const noexcept {
  const detail::method_data* method = info();
  return method != nullptr && method->signature().const_method;
}

const metadata_set& method::metadata() const noexcept {
  const auto* record = info();
  return record && record->metadata ? *record->metadata : detail::empty_metadata_set();
}

bool method::matches_arguments(std::span<const argument> arguments,
                               argument_match_options options) const noexcept {
  const detail::method_data* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

bool method::matches_arguments(std::span<const named_argument> arguments,
                               argument_match_options options) const noexcept {
  const detail::method_data* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

std::size_t method::default_argument_count() const noexcept {
  const detail::method_data* method = info();
  return method != nullptr ? method->default_arguments.size() : 0;
}

invoke_result method::invoke(any_ref object, std::span<const argument> arguments,
                             argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method::invoke(const_any_ref object, std::span<const argument> arguments,
                             argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method::invoke(any_ref object, std::span<const named_argument> arguments,
                             argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method::invoke(const_any_ref object, std::span<const named_argument> arguments,
                             argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method::invoke(std::span<const argument> arguments,
                             argument_match_options options) const {
  const detail::method_data* method = info();
  if (method == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return method->invoke(nullptr, false, arguments,
                        {options, detail::type_access::registry_of(owner_)});
}

invoke_result method::invoke(std::span<const named_argument> arguments,
                             argument_match_options options) const {
  const detail::method_data* method = info();
  if (method == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return method->invoke(nullptr, false, arguments,
                        {options, detail::type_access::registry_of(owner_)});
}

const detail::method_data* method::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return method_;
}

overload_set::overload_set(const detail::overload_set_data* data, meta::type owner,
                           const detail::member_path* path) noexcept
    : owner_(std::move(owner)), path_(path), data_(data) {}

bool overload_set::valid() const noexcept { return data_ != nullptr && data_->valid(); }

base::string_name overload_set::name() const noexcept {
  const detail::overload_set_data* data = info();
  return data != nullptr ? data->name() : base::string_name{};
}

method
detail::member_projection<method, detail::method_data>::operator()(std::size_t i) const noexcept {
  return detail::method_access::make(first + i, owner, path);
}

overload_range overload_set::overloads() const noexcept {
  const auto* group = info();
  if (!group)
    return {};
  auto records = group->overloads();
  return {records.size(), {owner_, records.data(), path_}};
}

method overload_set::single() const {
  const detail::overload_set_data* data = info();
  return data != nullptr ? detail::method_access::make(data->single(), owner_, path_) : method{};
}

method_match_result overload_set::match(std::span<const argument> arguments,
                                        argument_match_options options) const {
  const detail::overload_set_data* data = info();
  if (!data || !arguments_in_context(owner_, arguments)) {
    return method_match_result::none();
  }

  const detail::method_resolution result =
      data->match(arguments, {options, detail::type_access::registry_of(owner_)});
  if (result.kind == method_match_kind::ambiguous) {
    return method_match_result::ambiguous();
  }

  return result.matched()
             ? method_match_result::matched(
                   detail::method_access::make(result.method, owner_, path_), result.kind)
             : method_match_result::none();
}

method_match_result overload_set::match(std::span<const named_argument> arguments,
                                        argument_match_options options) const {
  const detail::overload_set_data* data = info();
  if (!data || !arguments_in_context(owner_, arguments)) {
    return method_match_result::none();
  }

  const detail::method_resolution result =
      data->match(arguments, {options, detail::type_access::registry_of(owner_)});
  if (result.kind == method_match_kind::ambiguous) {
    return method_match_result::ambiguous();
  }

  return result.matched()
             ? method_match_result::matched(
                   detail::method_access::make(result.method, owner_, path_), result.kind)
             : method_match_result::none();
}

method overload_set::resolve(std::span<const argument> arguments,
                             argument_match_options options) const {
  return match(arguments, options).value();
}

method overload_set::resolve(std::span<const named_argument> arguments,
                             argument_match_options options) const {
  return match(arguments, options).value();
}

invoke_result overload_set::invoke(any_ref object, std::span<const argument> arguments,
                                   argument_match_options options) const {
  return invoke_positional(object, arguments, options, true);
}

invoke_result overload_set::invoke_positional(any_ref object, std::span<const argument> arguments,
                                              argument_match_options options,
                                              bool allow_reference) const {
  return invoke_member(info(), owner_, path_, object, arguments, options, allow_reference);
}

invoke_result overload_set::invoke(const_any_ref object, std::span<const argument> arguments,
                                   argument_match_options options) const {
  return invoke_positional(object, arguments, options, true);
}

invoke_result overload_set::invoke_positional(const_any_ref object,
                                              std::span<const argument> arguments,
                                              argument_match_options options,
                                              bool allow_reference) const {
  return invoke_member(info(), owner_, path_, object, arguments, options, allow_reference);
}

invoke_result overload_set::invoke(any_ref object, std::span<const named_argument> arguments,
                                   argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result overload_set::invoke(const_any_ref object, std::span<const named_argument> arguments,
                                   argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result overload_set::invoke(std::span<const argument> arguments,
                                   argument_match_options options) const {
  return invoke_positional(arguments, options, true);
}

invoke_result overload_set::invoke_positional(std::span<const argument> arguments,
                                              argument_match_options options,
                                              bool allow_reference) const {
  const detail::overload_set_data* data = info();
  if (data == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return data->invoke(nullptr, false, arguments, {options, context(), allow_reference});
}

invoke_result overload_set::invoke(std::span<const named_argument> arguments,
                                   argument_match_options options) const {
  const detail::overload_set_data* data = info();
  if (data == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return data->invoke(nullptr, false, arguments,
                      {options, detail::type_access::registry_of(owner_)});
}

const registry* overload_set::context() const noexcept {
  return detail::type_access::registry_of(owner_);
}

const detail::overload_set_data* overload_set::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return data_;
}

} // namespace caors::meta
