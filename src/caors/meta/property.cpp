// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property.h"
#include "caors/meta/cap/enumeration.h"
#include "caors/meta/detail/argument_access.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/metadata.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/any_ref.h"
#include "caors/meta/value/value.h"
#include "caors/meta/value_ops.h"
#include "detail/member_address.h"

#include "detail/registry_state.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace {

[[nodiscard]] detail::layer_call_guard
call_guard_for(const std::shared_ptr<detail::registry_layer_state>& layer) noexcept {
  return detail::layer_call_guard{layer};
}

[[nodiscard]] any_ref
bind_ref_to_layer(any_ref source, meta::type source_type,
                  const std::shared_ptr<detail::registry_layer_state>& layer) noexcept {
  if (!source) {
    return {};
  }
  if (!layer) {
    return detail::any_ref_access::from_erased(source_type, source.data(), source.writable());
  }
  const meta::type bound_type =
      detail::type_access::make(detail::type_access::registry_of(source_type),
                                detail::type_access::data_of(source_type), layer);
  return detail::any_ref_access::from_erased(bound_type, source.data(), source.writable());
}

[[nodiscard]] bool should_try_property_conversion(property_write_options options) noexcept {
  return options.conversion_policy != argument_conversion_policy::exact_only ||
         options.allow_custom_conversions;
}

template <typename Target>
[[nodiscard]] std::optional<any>
try_make_converted_property_any_for_type(meta::type expected, const meta::value& source,
                                         property_write_options options) {
  using target_type = std::remove_cv_t<std::remove_reference_t<Target>>;
  const meta::type actual = meta::resolve<target_type>();
  if (!expected || !actual || expected.id() != actual.id()) {
    return std::nullopt;
  }

  argument argument_value = source.to_argument();
  if (!argument_value) {
    return std::nullopt;
  }

  std::optional<argument> converted = detail::try_convert_argument<target_type>(
      argument_value, options.conversion_policy, options.allow_custom_conversions);
  if (!converted.has_value()) {
    return std::nullopt;
  }

  const target_type* value = converted->try_get<target_type>();
  return value != nullptr ? std::optional<any>{any::from(*value)} : std::nullopt;
}

template <typename... Targets>
[[nodiscard]] std::optional<any>
try_make_converted_property_any_from_known(meta::type expected, const meta::value& source,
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
      const std::int64_t* value = converted->try_get<std::int64_t>();
      return value != nullptr && target.write(*value);
    }
  } else if (auto converted = detail::try_convert_numeric_argument<std::uint64_t>(argument_value)) {
    const std::uint64_t* value = converted->try_get<std::uint64_t>();
    return value != nullptr && target.write(*value);
  }

  return false;
}

[[nodiscard]] std::optional<any>
try_make_converted_enum_property_any(meta::type expected, const meta::value& source,
                                     property_write_options options) {
  if (!expected || expected.kind() != meta::type_kind::enumeration ||
      !should_try_property_conversion(options)) {
    return std::nullopt;
  }

  argument argument_value = source.to_argument();
  if (!argument_value) {
    return std::nullopt;
  }

  const detail::layer_call_guard guard{expected};
  if (!guard)
    return std::nullopt;
  any target = any::default_construct(expected);
  const auto capability = expected.capability<cap::enumeration>();
  auto view = capability.bind<cap::access::read_write>(target.ref());
  if (!view || !try_set_enum_from_argument(capability, *view, argument_value)) {
    return std::nullopt;
  }

  return target;
}

[[nodiscard]] std::optional<any> try_make_converted_property_any(meta::type expected,
                                                                 const meta::value& source,
                                                                 property_write_options options) {
  if (std::optional<any> enum_value =
          try_make_converted_enum_property_any(expected, source, options)) {
    return enum_value;
  }

  return try_make_converted_property_any_from_known<
      bool, char, signed char, unsigned char, short, unsigned short, int, unsigned int, long,
      unsigned long, long long, unsigned long long, float, double, long double, base::string_name,
      core::string, std::string, std::string_view, base::guid, base::type_guid>(
      expected, source, options);
}

[[nodiscard]] bool try_set_converted_runtime_value(const detail::property_record& property,
                                                   void* object, const meta::value& source,
                                                   property_write_options options) {
  if (!should_try_property_conversion(options)) {
    return false;
  }

  std::optional<any> converted =
      try_make_converted_property_any(property.get_type(), source, options);
  return converted.has_value() && property.try_set_value(object, *converted);
}

} // namespace

property::property(const detail::property_record* property,
                   std::shared_ptr<detail::registry_layer_state> layer, meta::type owner) noexcept
    : property_(property), layer_(std::move(layer)), owner_(std::move(owner)) {}

bool property::valid() const noexcept {
  return property_ != nullptr && (layer_ == nullptr || layer_->active()) && property_->valid();
}

base::string_name property::name() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr ? property->name() : base::string_name{};
}

meta::type property::get_owner_type() const noexcept {
  const detail::property_record* property = info();
  return property ? (owner_ ? owner_ : property->get_owner_type()) : meta::type{};
}

meta::type property::get_type() const noexcept {
  const detail::property_record* property = info();
  return property ? property->storage_info(detail::type_access::registry_of(owner_)).value_type
                  : meta::type{};
}

meta::type property::get_value_type() const noexcept { return get_type().get_value_type(); }

meta::type property::get_element_type() const noexcept { return get_value_type(); }

meta::type property::get_key_type() const noexcept { return get_type().get_key_type(); }

meta::type property::get_first_type() const noexcept { return get_key_type(); }

meta::type property::get_mapped_type() const noexcept { return get_value_type(); }

meta::type property::get_second_type() const noexcept { return get_value_type(); }

meta::type_kind property::kind() const noexcept { return get_type().kind(); }

meta::wrapper_semantics property::wrapper_semantics() const noexcept {
  return get_type().wrapper();
}

bool property::indirect() const noexcept { return get_type().indirect(); }

bool property::nullable() const noexcept { return get_type().nullable(); }

bool property::writable() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr && property->writable();
}

const metadata_set& property::metadata() const noexcept {
  const auto* record = info();
  return record ? record->metadata() : detail::empty_metadata_set();
}

const meta::metadata_value* property::find_metadata(meta::metadata_key key) const noexcept {
  return meta::find_metadata(metadata(), key);
}

std::size_t property::offset() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr ? property->offset() : 0;
}

std::size_t property::size() const noexcept {
  const meta::type meta = get_type();
  const meta::value_storage_ops* value_ops = meta.get_raw_ops<meta::value_storage_ops>();
  return value_ops != nullptr ? value_ops->layout.size : 0;
}

std::size_t property::alignment() const noexcept {
  const meta::type meta = get_type();
  const meta::value_storage_ops* value_ops = meta.get_raw_ops<meta::value_storage_ops>();
  return value_ops != nullptr ? value_ops->layout.alignment : 0;
}

const detail::property_record* property::info() const noexcept {
  if (!valid()) {
    return nullptr;
  }

  return property_;
}

any property::get_any(const const_any_ref& object) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  const void* address = detail::member_address(owner_, object);
  if (!property || !address) {
    return {};
  }

  return property->get_value(address, get_type());
}

any property::get_any() const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  if (property == nullptr) {
    return {};
  }

  return property->get_value(nullptr);
}

meta::value property::get_value(const any_ref& object) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  const void* address = detail::member_address(owner_, object);
  if (!property || !address) {
    return {};
  }
  return object.writable() ? property->get_runtime_value(const_cast<void*>(address), get_type())
                           : property->get_runtime_value(address, get_type());
}

meta::value property::get_value() const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  return property != nullptr ? property->get_runtime_value(static_cast<const void*>(nullptr))
                             : meta::value{};
}

any_ref property::get_ref(const any_ref& object) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  const void* address = detail::member_address(owner_, object);
  if (!property || !address) {
    return {};
  }

  any_ref result = object.writable() ? property->get_ref(const_cast<void*>(address))
                                     : property->get_ref(address);
  return bind_ref_to_layer(result, get_type(), layer_);
}

any_ref property::get_ref() const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return {};
  }
  const detail::property_record* property = info();
  if (property == nullptr) {
    return {};
  }

  return bind_ref_to_layer(property->get_ref(static_cast<const void*>(nullptr)), get_type(),
                           layer_);
}

bool property::try_set_any(const any_ref& object, const any& source) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  void* address = detail::mutable_member_address(owner_, object);
  if (!property || !address) {
    return false;
  }

  return property->try_set_value(address, source);
}

bool property::try_set_any(const any& source) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  if (property == nullptr) {
    return false;
  }

  return property->try_set_value(nullptr, source);
}

bool property::try_set_value(const any_ref& object, const meta::value& source) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  void* address = detail::mutable_member_address(owner_, object);
  if (!property || !address) {
    return false;
  }
  return property->try_set_runtime_value(address, source);
}

bool property::try_set_value(const any_ref& object, const meta::value& source,
                             property_write_options options) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  void* address = detail::mutable_member_address(owner_, object);
  if (!property || !address) {
    return false;
  }
  return property->try_set_runtime_value(address, source) ||
         try_set_converted_runtime_value(*property, address, source, options);
}

bool property::try_set_value(const meta::value& source) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  return property != nullptr && property->try_set_runtime_value(nullptr, source);
}

bool property::try_set_value(const meta::value& source, property_write_options options) const {
  const auto guard = call_guard_for(layer_);
  if (!guard) {
    return false;
  }
  const detail::property_record* property = info();
  return property != nullptr &&
         (property->try_set_runtime_value(nullptr, source) ||
          try_set_converted_runtime_value(*property, nullptr, source, options));
}

bool property::is_sequence() const noexcept { return kind() == meta::type_kind::sequence; }

bool property::is_set() const noexcept { return kind() == meta::type_kind::set; }

bool property::is_associative() const noexcept { return kind() == meta::type_kind::associative; }

bool property::is_pair() const noexcept { return kind() == meta::type_kind::pair; }

bool property::is_tuple() const noexcept { return kind() == meta::type_kind::tuple; }

bool property::is_variant() const noexcept { return kind() == meta::type_kind::variant; }

} // namespace caors::meta
