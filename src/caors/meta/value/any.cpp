// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/any_ref.h"
#include "caors/meta/registry_ref.h"

#include "caors/meta/value/detail/any_construction.h"

#include <memory>
#include <utility>

namespace caors::meta {

any_ref make_any_ref(const registry_ref& target, any_ref source) {
  return detail::any_ref_access::from_erased(target.resolve(source.get_type()), source.data());
}

const_any_ref make_any_ref(const registry_ref& target, const_any_ref source) {
  return detail::any_ref_access::from_erased(target.resolve(source.get_type()), source.data());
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

any detail::any_construction::adopt(type target, void* data,
                                    caors::memory::memory_resource* resource,
                                    void (*destroy)(caors::memory::memory_resource*,
                                                    void*) noexcept) {
  if (!data)
    return {};
  struct factory_deleter {
    caors::memory::memory_resource* resource;
    void (*destroy)(caors::memory::memory_resource*, void*) noexcept;
    void operator()(void* object) const noexcept { destroy(resource, object); }
  };
  using owner = std::unique_ptr<void, factory_deleter>;
  owner object{data, factory_deleter{resource, destroy}};
  any result(target, resource);
  result.storage_.emplace<owner>(std::move(object));
  result.factory_object_ = data;
  return result;
}

any any::default_construct(meta::type type) { return default_construct(type, nullptr); }

bool any::valid() const noexcept { return storage_.data() != nullptr; }

meta::type any::get_type() const noexcept { return valid() ? type_ : meta::type{}; }

const void* any::data() const& noexcept {
  return valid() && factory_object_ ? factory_object_ : storage_.data();
}

void* any::data() & noexcept {
  return valid() && factory_object_ ? factory_object_ : storage_.data();
}

any_ref any::borrow() & { return detail::any_ref_access::from_erased(get_type(), data()); }
const_any_ref any::borrow() const& {
  return detail::any_ref_access::from_erased(get_type(), data());
}

const_any_ref any::borrow_const() const& { return borrow(); }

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
  return source && ops && ops->copy_assign && ops->copy_assign(data(), source);
}

any any::copy_from_raw(meta::type type, const void* source) {
  return copy_from_raw(type, source, nullptr);
}

any any::copy_from_raw(meta::type type, const void* source,
                       caors::memory::memory_resource* resource) {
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

any any::clone(caors::memory::memory_resource* resource) const {
  return copy_from_raw(get_type(), data(), resource);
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
