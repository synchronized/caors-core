// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/value/view_factory.h"

#include "caors/meta/detail/pair_storage.h"
#include "caors/meta/detail/tuple_storage.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/query.h"
#include "caors/meta/value/any_ref.h"

#include "../detail/registry_state.h"

#include <utility>

namespace caors::meta {
namespace {

template <typename Storage>
[[nodiscard]] const Storage* storage_for(const meta::type& type) noexcept {
  const auto* record = detail::type_access::data_of(type);
  const auto* storage = record ? std::get_if<const Storage*>(&record->builtin()) : nullptr;
  return storage ? *storage : nullptr;
}

[[nodiscard]] detail::layer_call_guard call_guard_for(const meta::type& type) noexcept {
  return detail::layer_call_guard{detail::type_access::layer_of(type)};
}

} // namespace

pair_view make_pair_view(any_ref source) noexcept {
  const meta::type type = source.get_type();
  const auto guard = call_guard_for(type);
  if (!guard || !source.valid() || !storage_for<detail::pair_storage>(type)) {
    return {};
  }

  return pair_view{type, source.data(), source.writable()};
}

tuple_view make_tuple_view(any_ref source) noexcept {
  const meta::type type = source.get_type();
  const auto guard = call_guard_for(type);
  if (!guard || !source.valid() || !storage_for<detail::tuple_storage>(type)) {
    return {};
  }

  return tuple_view{type, source.data(), source.writable()};
}

bool pair_view::valid() const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return false;
  const detail::pair_storage* info = data();
  return info != nullptr && info->valid() && storage_ != nullptr;
}

meta::type pair_view::get_first_type() const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return {};
  }
  const detail::pair_storage* info = data();
  return valid() && info->get_key_type != nullptr ? info->get_key_type(type_) : meta::type{};
}

meta::type pair_view::get_value_type() const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return {};
  }
  const detail::pair_storage* info = data();
  return valid() && info->get_value_type != nullptr ? info->get_value_type(type_) : meta::type{};
}

any_ref pair_view::first_ref() const {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return {};
  }
  const detail::pair_storage* info = data();
  if (!valid() || info->first == nullptr) {
    return {};
  }

  const void* value = nullptr;
  bool value_writable = false;
  if (writable() && info->mutable_first != nullptr) {
    value = info->mutable_first(const_cast<void*>(storage_));
    value_writable = value != nullptr;
  }
  if (!value) {
    value = info->first(storage_);
  }

  if (value == nullptr) {
    return {};
  }

  return detail::any_ref_access::from_erased(get_first_type(), value, value_writable);
}

any_ref pair_view::second_ref() const {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return {};
  }
  const detail::pair_storage* info = data();
  if (!valid() || info->second == nullptr) {
    return {};
  }

  const void* value = nullptr;
  bool value_writable = false;
  if (writable() && info->mutable_second != nullptr) {
    value = info->mutable_second(const_cast<void*>(storage_));
    value_writable = value != nullptr;
  }
  if (!value) {
    value = info->second(storage_);
  }

  if (value == nullptr) {
    return {};
  }

  return detail::any_ref_access::from_erased(get_value_type(), value, value_writable);
}

any_ref pair_view::value_ref() const { return second_ref(); }

bool pair_view::set_first(const any& value) const {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return false;
  if (!writable() || !value.valid() || value.get_type().id() != get_first_type().id()) {
    return false;
  }

  any_ref target = first_ref();
  return target.valid() && target.try_set(value);
}

bool pair_view::set_second(const any& value) const {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return false;
  if (!writable() || !value.valid() || value.get_type().id() != get_value_type().id()) {
    return false;
  }

  any_ref target = second_ref();
  return target.valid() && target.try_set(value);
}

pair_view::pair_view(meta::type type, const void* storage, bool writable) noexcept
    : type_(type), storage_(storage), writable_(writable) {}

const detail::pair_storage* pair_view::data() const noexcept {
  return storage_for<detail::pair_storage>(type_);
}

bool tuple_view::valid() const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return false;
  const detail::tuple_storage* info = data();
  return info != nullptr && info->valid() && storage_ != nullptr;
}

std::size_t tuple_view::size() const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return 0;
  const detail::tuple_storage* info = data();
  return valid() ? info->elements.size() : 0;
}

std::optional<meta::type> tuple_view::get_element_type(std::size_t index) const noexcept {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return std::nullopt;
  }
  const detail::tuple_storage* info = data();
  if (!valid() || index >= info->elements.size()) {
    return std::nullopt;
  }

  const detail::tuple_element_storage& element = info->elements[index];
  meta::type type =
      element.get_value_type != nullptr ? element.get_value_type(type_) : meta::type{};
  if (!type) {
    return std::nullopt;
  }

  return type;
}

any_ref tuple_view::element_ref(std::size_t index) const {
  const auto guard = call_guard_for(type_);
  if (!guard) {
    return {};
  }
  const detail::tuple_storage* info = data();
  if (!valid() || index >= info->elements.size()) {
    return {};
  }

  const detail::tuple_element_storage& element_data = info->elements[index];
  const void* value = nullptr;
  bool value_writable = false;
  if (writable() && element_data.mutable_element != nullptr) {
    value = element_data.mutable_element(const_cast<void*>(storage_));
    value_writable = value != nullptr;
  }
  if (!value && element_data.element != nullptr) {
    value = element_data.element(storage_);
  }

  if (value == nullptr) {
    return {};
  }

  const meta::type element_type =
      element_data.get_value_type != nullptr ? element_data.get_value_type(type_) : meta::type{};
  return detail::any_ref_access::from_erased(element_type, value, value_writable);
}

bool tuple_view::set_element(std::size_t index, const any& value) const {
  const auto guard = call_guard_for(type_);
  if (!guard)
    return false;
  const std::optional<meta::type> expected = get_element_type(index);
  if (!writable() || !expected.has_value() || !value.valid() ||
      value.get_type().id() != expected->id()) {
    return false;
  }

  any_ref target = element_ref(index);
  return target.valid() && target.try_set(value);
}

tuple_view::tuple_view(meta::type type, const void* storage, bool writable) noexcept
    : type_(type), storage_(storage), writable_(writable) {}

const detail::tuple_storage* tuple_view::data() const noexcept {
  return storage_for<detail::tuple_storage>(type_);
}

} // namespace caors::meta
