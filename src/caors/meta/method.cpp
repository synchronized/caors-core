// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/method.h"

#include "caors/meta/detail/type/access.h"
#include "detail/method/access.h"
#include "detail/method/overloads_record.h"
#include "detail/query/member_address.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace {

const argument& parameter_of(const argument& value) noexcept { return value; }
const argument& parameter_of(const named_argument& value) noexcept { return value.value; }

template <typename Arg>
bool arguments_in_context(const meta::type& owner, std::span<const Arg> args) noexcept {
  const auto* registry = detail::type_access::registry_of(owner);
  if (!registry)
    return true;
  for (const auto& item : args)
    if (detail::type_access::registry_of(parameter_of(item).get_type()) != registry)
      return false;
  return true;
}

template <typename Record, typename Arg, cap::access A>
invoke_result invoke_member(const Record* record, const meta::type& owner,
                            const detail::base_cast_path* path, basic_any_ref<A> host,
                            std::span<const Arg> args, argument_match_options options,
                            bool allow_reference = true) {
  if (!record)
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  const auto* address = detail::member_address(owner, host, path);
  if (!address)
    return invoke_result::failed(invoke_failure_reason::invalid_object);
  if (!arguments_in_context(owner, args))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return record->invoke(address, host.writable(), args,
                        {options, detail::type_access::registry_of(owner), allow_reference});
}

template <typename Record, typename Arg>
invoke_result invoke_global(const Record* record, const meta::type& owner, std::span<const Arg> args,
                            argument_match_options options, bool allow_reference = true) {
  if (!record)
    return invoke_result::failed(invoke_failure_reason::invalid_method);
  if (!arguments_in_context(owner, args))
    return invoke_result::failed(invoke_failure_reason::argument_mismatch);
  return record->invoke(nullptr, false, args,
                        {options, detail::type_access::registry_of(owner), allow_reference});
}

template <typename Arg>
method_match_result match_overload(const detail::overloads_record* group, const meta::type& owner,
                                   const detail::base_cast_path* path, std::span<const Arg> args,
                                   argument_match_options options) {
  if (!group || !arguments_in_context(owner, args))
    return method_match_result::none();
  const auto result = group->match(args, {options, detail::type_access::registry_of(owner)});
  if (result.kind == method_match_kind::ambiguous)
    return method_match_result::ambiguous();
  if (!result.matched())
    return method_match_result::none();
  return method_match_result::matched(detail::method_access::make(result.method, owner, path),
                                      result.kind);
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
               const detail::base_cast_path* path) noexcept
    : owner_(std::move(owner)), path_(path), method_(method) {}

bool method::valid() const noexcept { return method_ != nullptr && method_->valid(); }

caors::string_name method::name() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->name : caors::string_name{};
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
  return record ? record->signature().parameters : std::span<const parameter_descriptor>{};
}

std::size_t method::parameter_count() const noexcept { return parameters().size(); }

std::optional<meta::type> method::get_parameter_type(std::size_t index) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr
             ? method->signature().parameter_type(index, detail::type_access::registry_of(owner_))
             : std::nullopt;
}

caors::string_name method::get_parameter_name(std::size_t index) const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->parameters().name_at(index) : caors::string_name{};
}

bool method::const_method() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr && method->signature().const_method;
}

const metadata_set& method::metadata() const noexcept {
  const auto* record = info();
  return record ? record->metadata() : detail::empty_metadata_set();
}

bool method::matches_arguments(std::span<const argument> arguments,
                               argument_match_options options) const {
  const detail::method_record* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

bool method::matches_arguments(std::span<const named_argument> arguments,
                               argument_match_options options) const {
  const detail::method_record* method = info();
  return method != nullptr && arguments_in_context(owner_, arguments) &&
         method->matches_arguments(arguments, {options, detail::type_access::registry_of(owner_)});
}

std::size_t method::default_argument_count() const noexcept {
  const detail::method_record* method = info();
  return method != nullptr ? method->parameters().default_count() : 0;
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
  return invoke_global(info(), owner_, arguments, options);
}

invoke_result method::invoke(std::span<const named_argument> arguments,
                             argument_match_options options) const {
  return invoke_global(info(), owner_, arguments, options);
}

const detail::method_record* method::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return method_;
}

overloads::overloads(const detail::overloads_record* data, meta::type owner,
                     const detail::base_cast_path* path) noexcept
    : owner_(std::move(owner)), path_(path), data_(data) {}

bool overloads::valid() const noexcept { return data_ != nullptr; }

caors::string_name overloads::name() const noexcept {
  return data_ ? data_->name() : caors::string_name{};
}

method
detail::member_projection<method, detail::method_record>::operator()(std::size_t i) const noexcept {
  return detail::method_access::make(first + i, owner, path);
}

overload_range overloads::methods() const noexcept {
  if (!data_)
    return {};
  auto records = data_->methods();
  return {records.size(), {owner_, records.data(), path_}};
}

overloads::iterator overloads::begin() const noexcept {
  return {{owner_, data_ ? data_->methods().data() : nullptr, path_}, 0};
}

overloads::iterator overloads::end() const noexcept {
  auto it = begin();
  it.index_ = size();
  return it;
}

method overloads::single() const {
  return data_ ? detail::method_access::make(data_->single(), owner_, path_) : method{};
}

method_match_result overloads::match(std::span<const argument> arguments,
                                     argument_match_options options) const {
  return match_overload(data_, owner_, path_, arguments, options);
}

method_match_result overloads::match(std::span<const named_argument> arguments,
                                     argument_match_options options) const {
  return match_overload(data_, owner_, path_, arguments, options);
}

method overloads::resolve(std::span<const argument> arguments,
                          argument_match_options options) const {
  return match(arguments, options).value();
}

method overloads::resolve(std::span<const named_argument> arguments,
                          argument_match_options options) const {
  return match(arguments, options).value();
}

invoke_result overloads::invoke(any_ref object, std::span<const argument> arguments,
                                argument_match_options options) const {
  return invoke_positional(object, arguments, options, true);
}

invoke_result overloads::invoke_positional(any_ref object, std::span<const argument> arguments,
                                           argument_match_options options,
                                           bool allow_reference) const {
  return invoke_member(data_, owner_, path_, object, arguments, options, allow_reference);
}

invoke_result overloads::invoke(const_any_ref object, std::span<const argument> arguments,
                                argument_match_options options) const {
  return invoke_positional(object, arguments, options, true);
}

invoke_result overloads::invoke_positional(const_any_ref object,
                                           std::span<const argument> arguments,
                                           argument_match_options options,
                                           bool allow_reference) const {
  return invoke_member(data_, owner_, path_, object, arguments, options, allow_reference);
}

invoke_result overloads::invoke(any_ref object, std::span<const named_argument> arguments,
                                argument_match_options options) const {
  return invoke_member(data_, owner_, path_, object, arguments, options);
}

invoke_result overloads::invoke(const_any_ref object, std::span<const named_argument> arguments,
                                argument_match_options options) const {
  return invoke_member(data_, owner_, path_, object, arguments, options);
}

invoke_result overloads::invoke(std::span<const argument> arguments,
                                argument_match_options options) const {
  return invoke_positional(arguments, options, true);
}

invoke_result overloads::invoke_positional(std::span<const argument> arguments,
                                           argument_match_options options,
                                           bool allow_reference) const {
  return invoke_global(data_, owner_, arguments, options, allow_reference);
}

invoke_result overloads::invoke(std::span<const named_argument> arguments,
                                argument_match_options options) const {
  return invoke_global(data_, owner_, arguments, options);
}

const registry* overloads::context() const noexcept {
  return detail::type_access::registry_of(owner_);
}

} // namespace caors::meta
