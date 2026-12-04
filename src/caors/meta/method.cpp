// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/method.h"

#include "caors/meta/detail/method_access.h"
#include "caors/meta/detail/method_record.h"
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
                            std::span<const Arg> args, argument_match_options options) {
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
                        {options, detail::type_access::registry_of(owner)});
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

method::method(const detail::method_record* method, meta::type owner,
               const detail::member_path* path) noexcept
    : owner_(std::move(owner)), path_(path), method_(method) {}

bool method::valid() const noexcept { return method_ != nullptr && method_->valid(); }

base::string_name method::name() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->name() : base::string_name{};
}

meta::type method::get_owner_type() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->get_owner_type(detail::type_access::registry_of(owner_))
                           : meta::type{};
}

meta::type method::get_return_type() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->get_return_type(detail::type_access::registry_of(owner_))
                           : meta::type{};
}

invoke_result_kind method::return_kind() const noexcept {
  const auto* record = info();
  return record ? record->signature().return_kind : invoke_result_kind::failed;
}

std::span<const parameter_descriptor> method::parameters() const noexcept {
  const auto* record = info();
  return record ? record->parameters() : std::span<const parameter_descriptor>{};
}

std::size_t method::parameter_count() const noexcept { return parameters().size(); }

std::optional<meta::type> method::get_parameter_type(std::size_t index) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr
             ? method->get_parameter_type(index, detail::type_access::registry_of(owner_))
             : std::nullopt;
}

base::string_name method::get_parameter_name(std::size_t index) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->get_parameter_name(index) : base::string_name{};
}

bool method::const_method() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr && method->const_method();
}

const metadata_set& method::metadata() const noexcept {
  const auto* record = info();
  return record ? record->metadata() : detail::empty_metadata_set();
}

bool method::matches_arguments(std::span<const argument> arguments,
                               argument_match_options options) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

bool method::matches_arguments(std::span<const named_argument> arguments,
                               argument_match_options options) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

std::size_t method::default_argument_count() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->default_argument_count() : 0;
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
  const detail::method_record* method = info();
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
  const detail::method_record* method = info();
  if (method == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return method->invoke(nullptr, false, arguments,
                        {options, detail::type_access::registry_of(owner_)});
}

const detail::method_record* method::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return method_;
}

method_set::method_set(const detail::method_set_record* method_set, meta::type owner,
                       const detail::member_path* path) noexcept
    : owner_(std::move(owner)), path_(path), method_set_(method_set) {}

bool method_set::valid() const noexcept { return method_set_ != nullptr && method_set_->valid(); }

base::string_name method_set::name() const noexcept {
  const detail::method_set_record* method_set = info();
  return method_set != nullptr ? method_set->name() : base::string_name{};
}

std::size_t method_set::overload_count() const noexcept {
  const detail::method_set_record* method_set = info();
  return method_set != nullptr ? method_set->overload_count() : 0;
}

method method_set::overload_at(std::size_t index) const {
  const detail::method_set_record* method_set = info();
  return method_set != nullptr
             ? detail::method_access::make(method_set->overload_at(index), owner_, path_)
             : method{};
}

method method_set::single() const {
  const detail::method_set_record* method_set = info();
  return method_set != nullptr ? detail::method_access::make(method_set->single(), owner_, path_)
                               : method{};
}

method_match_result method_set::match(std::span<const argument> arguments,
                                      argument_match_options options) const {
  const detail::method_set_record* method_set = info();
  if (!method_set || !arguments_in_context(owner_, arguments)) {
    return method_match_result::none();
  }

  const detail::method_resolution result =
      method_set->match(arguments, {options, detail::type_access::registry_of(owner_)});
  if (result.kind == method_match_kind::ambiguous) {
    return method_match_result::ambiguous();
  }

  return result.matched()
             ? method_match_result::matched(
                   detail::method_access::make(result.method, owner_, path_), result.kind)
             : method_match_result::none();
}

method_match_result method_set::match(std::span<const named_argument> arguments,
                                      argument_match_options options) const {
  const detail::method_set_record* method_set = info();
  if (!method_set || !arguments_in_context(owner_, arguments)) {
    return method_match_result::none();
  }

  const detail::method_resolution result =
      method_set->match(arguments, {options, detail::type_access::registry_of(owner_)});
  if (result.kind == method_match_kind::ambiguous) {
    return method_match_result::ambiguous();
  }

  return result.matched()
             ? method_match_result::matched(
                   detail::method_access::make(result.method, owner_, path_), result.kind)
             : method_match_result::none();
}

method method_set::resolve(std::span<const argument> arguments,
                           argument_match_options options) const {
  return match(arguments, options).value();
}

method method_set::resolve(std::span<const named_argument> arguments,
                           argument_match_options options) const {
  return match(arguments, options).value();
}

invoke_result method_set::invoke(any_ref object, std::span<const argument> arguments,
                                 argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method_set::invoke(const_any_ref object, std::span<const argument> arguments,
                                 argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method_set::invoke(any_ref object, std::span<const named_argument> arguments,
                                 argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method_set::invoke(const_any_ref object, std::span<const named_argument> arguments,
                                 argument_match_options options) const {
  return invoke_member(info(), owner_, path_, object, arguments, options);
}

invoke_result method_set::invoke(std::span<const argument> arguments,
                                 argument_match_options options) const {
  const detail::method_set_record* method_set = info();
  if (method_set == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return method_set->invoke(nullptr, false, arguments,
                            {options, detail::type_access::registry_of(owner_)});
}

invoke_result method_set::invoke(std::span<const named_argument> arguments,
                                 argument_match_options options) const {
  const detail::method_set_record* method_set = info();
  if (method_set == nullptr) {
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  }

  if (!arguments_in_context(owner_, arguments))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return method_set->invoke(nullptr, false, arguments,
                            {options, detail::type_access::registry_of(owner_)});
}

const detail::method_set_record* method_set::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return method_set_;
}

} // namespace caors::meta
