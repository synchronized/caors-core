// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/any_ref.h"
#include "caors/meta/registry_ref.h"

#include <utility>

namespace caors::meta {

any_ref make_any_ref(const registry_ref& target, any_ref source) {
  return detail::any_ref_access::from_erased(target.resolve(source.get_type()), source.data(),
                                             source.writable());
}

const_any_ref make_any_ref(const registry_ref& target, const_any_ref source) {
  return make_any_ref(target, detail::any_ref_access::read_only(source)).as_const();
}

any::~any() = default;
any::any(any&& other) noexcept = default;
any& any::operator=(any&& other) noexcept {
  if (this != &other) {
    // 源值可能属于当前对象，释放原存储前先取出描述和工厂对象地址。
    const auto type = std::exchange(other.type_, {});
    auto* object = std::exchange(other.factory_object_, nullptr);
    storage_ = std::move(other.storage_);
    type_ = type;
    factory_object_ = object;
  }
  return *this;
}

any any::default_construct(type_id type) {
  const meta::type meta = caors::meta::find(type);
  return meta.valid() ? default_construct(meta) : any{};
}

any any::default_construct(meta::type type) { return default_construct(type, nullptr); }

any any::default_construct(type_id type, memory::memory_resource* result_resource) {
  const meta::type meta = caors::meta::find(type);
  return meta.valid() ? default_construct(meta, result_resource) : any{};
}

bool any::valid() const noexcept { return storage_.data() != nullptr; }

meta::type any::get_type() const noexcept { return valid() ? type_ : meta::type{}; }

const void* any::data() const noexcept {
  return valid() && factory_object_ ? factory_object_ : storage_.data();
}

void* any::mutable_data() noexcept {
  return valid() && factory_object_ ? factory_object_ : storage_.data();
}

any_ref any::ref() & { return detail::any_ref_access::from_erased(get_type(), data(), true); }
any_ref any::ref() const& { return detail::any_ref_access::from_erased(get_type(), data(), false); }

std::size_t any::size() const noexcept { return get_type().size(); }
std::size_t any::alignment() const noexcept { return get_type().alignment(); }

void any::reset() noexcept {
  storage_.reset();
  type_ = {};
  factory_object_ = nullptr;
}

void any::swap(any& other) noexcept {
  if (this == &other) {
    return;
  }

  any temporary{std::move(other)};
  other = std::move(*this);
  *this = std::move(temporary);
}

bool any::matches_type(const any& other) const noexcept {
  return valid() && other.valid() && get_type().id() == other.get_type().id() &&
         size() == other.size() && alignment() == other.alignment();
}

bool any::try_set(const any& source) {
  if (!matches_type(source)) {
    return false;
  }
  return try_set_raw(source.data());
}

bool any::try_set_raw(const void* source) {
  const auto* ops = get_type().native_ops();
  return source && ops && ops->copy_assign && ops->copy_assign(mutable_data(), source);
}

any any::copy_from_raw(meta::type type, const void* source) {
  return copy_from_raw(type, source, nullptr);
}

any any::copy_from_raw(meta::type type, const void* source, memory_resource* resource) {
  const auto* ops = type.storage_ops();
  if (!source || !ops || !ops->copy_construct)
    return {};
  any result(type, resource);
  result.storage_.emplace_erased(*ops, [&](void* dest) {
    ops->copy_construct(dest, source, resource);
    return true;
  });
  return result;
}

any any::clone(memory_resource* resource) const {
  return copy_from_raw(get_type(), data(), resource);
}

bool any_ref::valid() const noexcept { return type_.valid() && data_ != nullptr; }

meta::type any_ref::get_type() const noexcept { return valid() ? type_ : meta::type{}; }

const void* any_ref::data() const noexcept { return valid() ? data_ : nullptr; }

void* any_ref::mutable_data() const noexcept {
  return valid() && writable_ ? const_cast<void*>(data_) : nullptr;
}

std::size_t any_ref::size() const noexcept { return type_.size(); }

std::size_t any_ref::alignment() const noexcept { return type_.alignment(); }

bool any_ref::writable() const noexcept { return valid() && writable_; }

bool any_ref::assignable() const noexcept {
  const auto* ops = type_.native_ops();
  return writable() && ops != nullptr && ops->copy_assign != nullptr;
}

bool any_ref::matches_type(const any& other) const noexcept {
  return valid() && other.valid() && get_type().id() == other.get_type().id() &&
         size() == other.size() && alignment() == other.alignment();
}

bool any_ref::matches_type(const any_ref& other) const noexcept {
  return valid() && other.valid() && get_type().id() == other.get_type().id() &&
         size() == other.size() && alignment() == other.alignment();
}

bool any_ref::try_set(const any& source) const {
  const auto* ops = type_.native_ops();
  if (!matches_type(source) || !writable_ || ops == nullptr || ops->copy_assign == nullptr) {
    return false;
  }

  return ops->copy_assign(const_cast<void*>(data_), source.data());
}

bool any_ref::try_set(const any_ref& source) const {
  const auto* ops = type_.native_ops();
  if (!matches_type(source) || !writable_ || ops == nullptr || ops->copy_assign == nullptr) {
    return false;
  }

  return ops->copy_assign(const_cast<void*>(data_), source.data_);
}

bool any_ref::try_set(const const_any_ref& source) const {
  return try_set(detail::any_ref_access::read_only(source));
}

any any_ref::to_any() const { return any::copy_from_raw(get_type(), data_); }

any_ref any_ref::from_erased(meta::type type, const void* data, bool writable) noexcept {
  if (data == nullptr || !type) {
    return {};
  }

  any_ref result;
  result.type_ = type;
  result.data_ = data;
  result.writable_ = writable;
  return result;
}

any any::default_construct(meta::type type, memory::memory_resource* result_resource) {
  const auto* storage = type.storage_ops();
  const auto* native = type.native_ops();
  if (!storage || !native || !native->value_construct)
    return {};
  any result(type, result_resource);
  result.storage_.emplace_erased(*storage, [&](void* dest) {
    native->value_construct(dest, result_resource);
    return true;
  });
  return result;
}

void swap(any& lhs, any& rhs) noexcept { lhs.swap(rhs); }

} // namespace caors::meta
