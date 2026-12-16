// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property.h"
#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/type.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/any_ref.h"

#include "caors/meta/native_type_ops.h"
#include "detail/query/member_address.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace {

[[nodiscard]] bool should_try_property_conversion(property_write_options options) noexcept {
  return options.conversion_policy != argument_conversion_policy::exact_only ||
         options.allow_custom_conversions;
}

[[nodiscard]] bool write_property(const detail::property_record& record, meta::type expected,
                                  void* object, const any& source, property_write_options options) {
  if (!source || (!object && record.kind != detail::property_storage_kind::global))
    return false;
  if (source.get_type().id() == expected.id())
    return static_cast<bool>(record.set_copy(object, source.data(), source.get_type()));
  if (!should_try_property_conversion(options) || !record.ops->convert)
    return false;
  if (auto converted = record.ops->convert(expected, source, options);
      converted && *converted && converted->get_type().id() == expected.id())
    return static_cast<bool>(record.set_copy(object, converted->data(), converted->get_type()));
  return false;
}

} // namespace

property::property(const detail::property_record* property, meta::type owner,
                   const detail::base_cast_path* path) noexcept
    : record_(property), owner_(owner), path_(path) {
  const auto* registry = detail::type_access::registry_of(owner);
  if (property && registry)
    value_type_ = detail::type_access::record_of(property->ops->value(registry));
}

bool property::valid() const noexcept {
  // 发布前已校验的属性可直接使用缓存的值类型记录。
  return record_ && (value_type_ || record_->valid());
}

caors::string_name property::name() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr ? property->name : caors::string_name{};
}

meta::type property::get_declaring_type() const noexcept {
  return valid() && owner_ ? owner_ : meta::type{};
}

meta::type property::get_type() const noexcept {
  const auto* registry = detail::type_access::registry_of(owner_);
  if (value_type_)
    return detail::type_access::make(registry, value_type_);
  const auto* property = info();
  return property ? property->ops->value(registry) : meta::type{};
}

bool property::writable() const noexcept {
  const detail::property_record* property = info();
  return property != nullptr && property->writable();
}

const metadata_set& property::metadata() const noexcept {
  const auto* record = info();
  return record ? record->metadata() : detail::empty_metadata_set();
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

  return record_;
}

any property::get_any(const const_any_ref& object) const {
  const detail::property_record* property = info();
  const void* address = detail::member_address(owner_, object, path_);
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
  auto* address = detail::member_address(owner_, object, path_);
  if (!address || !valid())
    return {};
  return detail::any_ref_access::from_erased(get_type(), record_->borrow(address));
}

const_any_ref property::get_ref(const const_any_ref& object) const {
  const auto* address = detail::member_address(owner_, object, path_);
  if (!address || !valid())
    return {};
  return detail::any_ref_access::from_erased(get_type(), record_->borrow_const(address));
}

const_any_ref property::get_ref_unchecked(const void* object) const {
  const auto native = get_type();
  if (!native)
    return {};
  if (record_->kind == detail::property_storage_kind::member && object) {
    const auto* address = static_cast<const unsigned char*>(object) + record_->offset;
    return detail::any_ref_access::from_erased(native, address);
  }
  return detail::any_ref_access::from_erased(native, record_->borrow_const(object));
}

any_ref property::get_ref_unchecked(void* object) const {
  const auto native = get_type();
  if (!native || !record_->allows_mutable_borrow)
    return {};
  if (record_->kind == detail::property_storage_kind::member && object) {
    auto* address = static_cast<unsigned char*>(object) + record_->offset;
    return detail::any_ref_access::from_erased(native, address);
  }
  return detail::any_ref_access::from_erased(native, record_->borrow(object));
}

const_any_ref property::get_ref() const {
  const detail::property_record* property = info();
  if (property == nullptr) {
    return {};
  }

  return detail::any_ref_access::from_erased(get_type(), property->borrow_const(nullptr));
}

bool property::try_set_any(const any_ref& object, const any& source,
                           property_write_options options) const {
  const detail::property_record* property = info();
  void* address = detail::member_address(owner_, object, path_);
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
