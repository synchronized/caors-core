// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/string.h"
#include "caors/meta/property.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/call/detail/argument_conversion.h"
#include "caors/meta/detail/property/record.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/any_ref.h"

#include "caors/meta/native_type_ops.h"
#include "detail/member_address.h"

#include "detail/registry_state.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace {

[[nodiscard]] bool should_try_property_conversion(property_write_options options) noexcept {
  return options.conversion_policy != argument_conversion_policy::exact_only ||
         options.allow_custom_conversions;
}

template <typename Target>
[[nodiscard]] std::optional<any>
try_make_converted_property_any_for_type(meta::type expected, const any& source,
                                         property_write_options options) {
  using target_type = std::remove_cv_t<std::remove_reference_t<Target>>;
  if (!expected || expected.id() != type_id_of<target_type>()) {
    return std::nullopt;
  }

  argument argument_value = arg(source.borrow());
  if (!argument_value) {
    return std::nullopt;
  }

  return detail::try_convert_argument<target_type>(argument_value, options.conversion_policy,
                                                   options.allow_custom_conversions,
                                                   detail::type_access::registry_of(expected));
}

template <typename... Targets>
[[nodiscard]] std::optional<any>
try_make_converted_property_any_from_known(meta::type expected, const any& source,
                                           property_write_options options) {
  std::optional<any> result{};
  (([&] {
     if (!result.has_value()) {
       result = try_make_converted_property_any_for_type<Targets>(expected, source, options);
     }
   }()),
   ...);
  return result;
}

[[nodiscard]] bool
try_set_enum_from_argument(const cap::enumeration_facade& capability,
                           const cap::enumeration_view<cap::access::read_write>& target,
                           const argument& argument_value) {
  const std::optional<std::string_view> text = detail::try_get_argument_string_view(argument_value);
  if (text.has_value()) {
    if (const auto* entry = capability.find(*text))
      return target.write(entry->value);

    if (capability.is_signed()) {
      std::int64_t parsed = 0;
      return detail::parse_integral_argument(*text, parsed) && target.write(parsed);
    }

    std::uint64_t parsed = 0;
    return detail::parse_integral_argument(*text, parsed) && target.write(parsed);
  }

  if (capability.is_signed()) {
    if (auto converted = detail::try_convert_numeric_argument<std::int64_t>(argument_value)) {
      const std::int64_t* value = converted->try_cast<const std::int64_t>();
      return value != nullptr && target.write(*value);
    }
  } else if (auto converted = detail::try_convert_numeric_argument<std::uint64_t>(argument_value)) {
    const std::uint64_t* value = converted->try_cast<const std::uint64_t>();
    return value != nullptr && target.write(*value);
  }

  return false;
}

[[nodiscard]] std::optional<any>
try_make_converted_enum_property_any(meta::type expected, const any& source,
                                     property_write_options options) {
  const auto capability = expected.capability<cap::enumeration>();
  if (!capability || !should_try_property_conversion(options)) {
    return std::nullopt;
  }

  argument argument_value = arg(source.borrow());
  if (!argument_value) {
    return std::nullopt;
  }

  any target = any::default_construct(expected);
  auto view = capability.bind<cap::access::read_write>(target.borrow());
  if (!view || !try_set_enum_from_argument(capability, *view, argument_value)) {
    return std::nullopt;
  }

  return target;
}

[[nodiscard]] std::optional<any> try_make_converted_property_any(meta::type expected,
                                                                 const any& source,
                                                                 property_write_options options) {
  if (std::optional<any> enum_value =
          try_make_converted_enum_property_any(expected, source, options)) {
    return enum_value;
  }

  return try_make_converted_property_any_from_known<
      bool, char, signed char, unsigned char, short, unsigned short, int, unsigned int, long,
      unsigned long, long long, unsigned long long, float, double, long double, base::string_name,
      base::string, std::string, std::string_view, base::guid>(expected, source, options);
}

[[nodiscard]] bool write_property(const detail::property_record& record, meta::type expected,
                                  void* object, const any& source, property_write_options options) {
  if (!source || (!object && record.kind != detail::property_storage_kind::global))
    return false;
  if (source.get_type().id() == expected.id())
    return static_cast<bool>(record.set_copy(object, source.data(), source.get_type()));
  if (!should_try_property_conversion(options))
    return false;
  if (auto converted = try_make_converted_property_any(expected, source, options);
      converted && *converted && converted->get_type().id() == expected.id())
    return static_cast<bool>(record.set_copy(object, converted->data(), converted->get_type()));
  return false;
}

} // namespace

property::property(const detail::property_record* property, meta::type owner,
                   const detail::member_path* path) noexcept
    : property_(property), owner_(owner), path_(path) {
  const auto* registry = detail::type_access::registry_of(owner);
  if (property && registry && registry->frozen())
    frozen_value_type_ = property->ops->value(registry);
}

bool property::valid() const noexcept { return property_ != nullptr && property_->valid(); }

base::string_name property::name() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr ? property->name : base::string_name{};
}

meta::type property::get_owner_type() const noexcept {
  const detail::property_record* property = info();
  if (!property)
    return {};
  if (owner_)
    return owner_;
  return property->ops->owner ? property->ops->owner(nullptr) : meta::type{};
}

meta::type property::get_type() const noexcept {
  if (frozen_value_type_)
    return frozen_value_type_;
  const detail::property_record* property = info();
  return property ? property->ops->value(detail::type_access::registry_of(owner_))
                  : meta::type{};
}

bool property::writable() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr && property->writable();
}

const metadata_set& property::metadata() const noexcept {
  const auto* record = info();
  return record && record->metadata ? *record->metadata : detail::empty_metadata_set();
}

std::size_t property::offset() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr ? property->offset : 0;
}

std::size_t property::size() const noexcept {
  const meta::type meta = get_type();
  return meta.size();
}

std::size_t property::alignment() const noexcept {
  const meta::type meta = get_type();
  return meta.alignment();
}

const detail::property_record* property::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return property_;
}

any property::get_any(const const_any_ref& object) const {
  const detail::property_record* property = info();
  const void* address = detail::member_address(owner_, object);
  if (!property || !address) {
    return {};
  }

  return property->read(address, get_type()).value_or(any{});
}

any property::get_any() const {
  const detail::property_record* property = info();
  if (property == nullptr) {
    return {};
  }

  return property->read(nullptr, get_type()).value_or(any{});
}

any_ref property::get_ref(const any_ref& object) const {
  auto* address = detail::mutable_member_address(owner_, object);
  if (!address || !valid())
    return {};
  return detail::any_ref_access::from_erased(get_type(), property_->mutable_data(address));
}

const_any_ref property::get_ref(const const_any_ref& object) const {
  const auto* address = detail::member_address(owner_, object);
  if (!address || !valid())
    return {};
  return detail::any_ref_access::from_erased(get_type(), property_->data(address));
}

const_any_ref property::get_ref() const {
  const detail::property_record* property = info();
  if (property == nullptr) {
    return {};
  }

  return detail::any_ref_access::from_erased(get_type(), property->data(nullptr));
}

bool property::try_set_any(const any_ref& object, const any& source,
                           property_write_options options) const {
  const detail::property_record* property = info();
  void* address = detail::mutable_member_address(owner_, object);
  if (!property || !address) {
    return false;
  }

  return write_property(*property, get_type(), address, source, options);
}

bool property::try_set_any(const any& source, property_write_options options) const {
  const detail::property_record* property = info();
  if (property == nullptr) {
    return false;
  }

  return write_property(*property, get_type(), nullptr, source, options);
}

} // namespace caors::meta
