// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type/data.h"
#include "caors/containers/vector.h"
#include "caors/meta/detail/construction/data.h"
#include "caors/meta/error.h"

#include "caors/memory/resource.h"
#include "caors/meta/detail/property_data.h"
#include "caors/meta/registration/extension_builder.h"
#include "method/registration.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace caors::meta::detail {

struct type_details {
  // 空区间构造允许调试迭代器分配失败抛出，并兼容没有默认构造函数的签名类型。
  static constexpr std::move_iterator<construction_data*> empty_signatures{};
  explicit type_details(memory::memory_resource* resource)
      : bases(0, memory::allocator<parent_cast_ops>{resource}), annotations(*resource),
        properties(0, memory::allocator<property_data>{resource}),
        methods(0, memory::allocator<overload_set_data>{resource}),
        construction_records(empty_signatures, empty_signatures,
                             memory::allocator<construction_data>{resource}),
        nested_types(0, memory::allocator<nested_type_data>{resource}),
        capabilities(0, memory::allocator<cap::detail::capability_data>{resource}) {}

  caors::containers::vector<parent_cast_ops> bases;
  metadata_set annotations;
  caors::containers::vector<property_data> properties{};
  caors::containers::vector<overload_set_data> methods{};
  caors::containers::vector<construction_data> construction_records;
  caors::containers::vector<nested_type_data> nested_types{};
  caors::containers::vector<cap::detail::capability_data> capabilities{};
};

type_data::type_data(type_id type_key, string_name type_name, memory::memory_resource* resource)
    : id(type_key), name(type_name),
      resource_(resource != nullptr ? resource : &memory::default_resource()),
      details_(memory::make<type_details>(resource_, resource_)) {}

type_data::type_data(type_data&& other) noexcept
    : id(other.id), name(other.name), guid(other.guid), descriptor(other.descriptor),
      resource_(other.resource_), details_(std::exchange(other.details_, nullptr)) {}

type_data& type_data::operator=(type_data&& other) noexcept {
  if (this != &other) {
    if (details_ != nullptr) {
      memory::destroy(details_, resource_);
    }
    id = other.id;
    name = other.name;
    guid = other.guid;
    descriptor = other.descriptor;
    resource_ = other.resource_;
    details_ = std::exchange(other.details_, nullptr);
  }
  return *this;
}

type_data::~type_data() {
  if (details_ != nullptr) {
    memory::destroy(details_, resource_);
  }
}

void type_data::rebind_resource(memory::memory_resource* resource) {
  memory::memory_resource* resolved = resource != nullptr ? resource : &memory::default_resource();
  if (resolved == resource_) {
    return;
  }

  if (details_ == nullptr) {
    resource_ = resolved;
    return;
  }

  auto replacement = memory::make_unique<type_details>(resolved, resolved);
  replacement->bases = details_->bases;

  // 条目容器使用目标资源，擦除载荷保留原有资源和移动语义。
  auto& source = details_->annotations;
  auto& target = replacement->annotations;
  target.entries_.reserve(source.entries_.size());
  replacement->properties.reserve(details_->properties.size());
  replacement->methods.reserve(details_->methods.size());
  replacement->nested_types.reserve(details_->nested_types.size());
  replacement->capabilities.reserve(details_->capabilities.size());
  replacement->construction_records.reserve(details_->construction_records.size());
  replacement->properties.insert(replacement->properties.end(),
                                 std::make_move_iterator(details_->properties.begin()),
                                 std::make_move_iterator(details_->properties.end()));
  replacement->methods.insert(replacement->methods.end(),
                              std::make_move_iterator(details_->methods.begin()),
                              std::make_move_iterator(details_->methods.end()));

  replacement->nested_types.insert(replacement->nested_types.end(),
                                   std::make_move_iterator(details_->nested_types.begin()),
                                   std::make_move_iterator(details_->nested_types.end()));
  replacement->capabilities.insert(replacement->capabilities.end(),
                                   std::make_move_iterator(details_->capabilities.begin()),
                                   std::make_move_iterator(details_->capabilities.end()));

  replacement->construction_records.insert(
      replacement->construction_records.end(),
      std::make_move_iterator(details_->construction_records.begin()),
      std::make_move_iterator(details_->construction_records.end()));
  for (auto& entry : source.entries_)
    target.entries_.push_back(std::move(entry));
  memory::destroy(details_, resource_);
  details_ = replacement.release();
  resource_ = resolved;
}

type_details& type_data::ensure_details() {
  if (details_ == nullptr) {
    details_ = memory::make<type_details>(resource_, resource_);
  }
  return *details_;
}

std::span<const parent_cast_ops> type_data::bases() const noexcept {
  return details_ ? std::span<const parent_cast_ops>{details_->bases}
                  : std::span<const parent_cast_ops>{};
}

error type_data::add_base(parent_cast_ops base) {
  if (!base.valid())
    return registration_errc::invalid_type;
  auto& entries = ensure_details().bases;
  if (std::ranges::find(entries, base.parent, &parent_cast_ops::parent) != entries.end())
    return registration_errc::duplicate_component;
  entries.push_back(base);
  return {};
}

type_id type_data::parent_id() const noexcept {
  const auto entries = bases();
  return entries.size() == 1 ? entries.front().parent : type_id{};
}

const parent_cast_ops* type_data::parent_cast() const noexcept {
  const auto entries = bases();
  return entries.size() == 1 && entries.front().valid() ? &entries.front() : nullptr;
}

void type_data::set_parent_id(type_id parent_id) {
  auto& entries = ensure_details().bases;
  entries.clear();
  if (parent_id)
    entries.push_back({parent_id});
}

void type_data::set_parent_cast(parent_cast_ops cast) {
  ensure_details().bases.front() = cast;
}

error type_data::set_static_data(const type_descriptor* fallback) noexcept {
  if (!fallback || fallback->id != id) {
    return {registration_errc::invalid_type};
  }

  auto resolved = fallback->resolve_name(name);
  if (!resolved)
    return resolved.error();
  name = *resolved;

  if (guid && fallback->guid && guid != fallback->guid) {
    return {registration_errc::inconsistent_type};
  }
  if (!guid) {
    guid = fallback->guid;
  }

  descriptor = fallback;
  return {};
}

error type_data::validate() const noexcept {
  if (!id || !name || !descriptor)
    return registration_errc::invalid_type;
  for (const auto& base : bases()) {
    if (!base.parent || ((base.const_upcast == nullptr) != (base.mutable_upcast == nullptr)))
      return registration_errc::invalid_type;
  }
  return members_valid() ? error{} : error{registration_errc::invalid_type};
}

bool type_data::members_valid() const noexcept {
  const type_details* value = details_;
  if (value == nullptr) {
    return true;
  }

  for (const property_data& property : value->properties) {
    if (!property.valid()) {
      return false;
    }
  }

  for (const overload_set_data& overload_set : value->methods) {
    if (!overload_set.valid()) {
      return false;
    }
  }

  for (const nested_type_data& nested_type : value->nested_types) {
    if (!nested_type.valid()) {
      return false;
    }
  }

  for (const cap::detail::capability_data& capability : value->capabilities) {
    if (!capability.valid()) {
      return false;
    }
  }

  return true;
}

std::span<const construction_data> type_data::construction_records() const noexcept {
  return details_ ? std::span<const construction_data>{details_->construction_records}
                  : std::span<const construction_data>{};
}

metadata_set& type_data::construction_metadata(std::size_t index) {
  return details_->construction_records.at(index).metadata_;
}

std::optional<std::size_t> type_data::add_construction(construction_data&& signature) {
  auto& entries = ensure_details().construction_records;
  for (const auto& entry : entries) {
    if (entry.source_ != signature.source_)
      continue;
    // 工厂以具体函数的调用入口区分，构造函数以参数类型及传递方式区分。
    const bool duplicate = entry.source_ == construction_source::factory
                               ? entry.invoke_ == signature.invoke_
                               : std::ranges::equal(entry.parameters_, signature.parameters_);
    if (duplicate)
      return std::nullopt;
  }
  const auto index = entries.size();
  signature.index_ = index;
  entries.push_back(std::move(signature));
  return index;
}

const metadata_set& type_data::metadata() const noexcept {
  return details_ ? details_->annotations : empty_metadata_set();
}

metadata_set& type_data::annotations() { return ensure_details().annotations; }

std::span<const property_data> type_data::properties() const noexcept {
  return details_ ? std::span<const property_data>{details_->properties}
                  : std::span<const property_data>{};
}

const property_data* type_data::find_property_ptr(identity::string_name property_name) const noexcept {
  if (!property_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const property_data& property : value->properties) {
    if (property.name == property_name) {
      return &property;
    }
  }

  return nullptr;
}

property_data* type_data::mutable_find_property_ptr(identity::string_name property_name) noexcept {
  if (!property_name) {
    return nullptr;
  }

  for (property_data& property : ensure_details().properties) {
    if (property.name == property_name) {
      return &property;
    }
  }

  return nullptr;
}

property_data& type_data::property_at(std::size_t index) { return details_->properties.at(index); }

result<std::size_t> type_data::add_property(property_data property) {
  if (!property.valid())
    return unexpected{error{registration_errc::invalid_field}};
  if (find_property_ptr(property.name))
    return unexpected{error{registration_errc::duplicate_field}};
  auto& entries = ensure_details().properties;
  entries.push_back(std::move(property));
  return entries.size() - 1;
}

std::span<const overload_set_data> type_data::methods() const noexcept {
  return details_ ? std::span<const overload_set_data>{details_->methods}
                  : std::span<const overload_set_data>{};
}

const overload_set_data* type_data::find_method_ptr(identity::string_name method_name) const noexcept {
  if (!method_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const overload_set_data& overload_set : value->methods) {
    if (overload_set.name() == method_name) {
      return &overload_set;
    }
  }

  return nullptr;
}

method_data& type_data::method_at(method_position position) {
  return *details_->methods.at(position.group).mutable_overload_at(position.overload);
}

std::optional<method_position> type_data::add_method_overload(method_data method) {
  if (!method.valid())
    return std::nullopt;

  return register_overload(ensure_details().methods, std::move(method));
}

std::span<const nested_type_data> type_data::nested_types() const noexcept {
  return details_ ? std::span<const nested_type_data>{details_->nested_types}
                  : std::span<const nested_type_data>{};
}

const nested_type_data* type_data::find_nested_type_ptr(identity::string_name nested_name) const noexcept {
  if (!nested_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const nested_type_data& nested_type : value->nested_types) {
    if (nested_type.name == nested_name) {
      return &nested_type;
    }
  }

  return nullptr;
}

bool type_data::contains_nested_type(type_id nested_id) const noexcept {
  if (!nested_id) {
    return false;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return false;
  }
  for (const nested_type_data& nested_type : value->nested_types) {
    if (nested_type.nested_type == nested_id) {
      return true;
    }
  }

  return false;
}

error type_data::add_nested_type(nested_type_data nested_type) {
  if (!nested_type.valid()) {
    return {registration_errc::invalid_type};
  }

  if (find_nested_type_ptr(nested_type.name) != nullptr) {
    return {registration_errc::duplicate_name};
  }

  if (contains_nested_type(nested_type.nested_type)) {
    return {registration_errc::duplicate_id};
  }

  ensure_details().nested_types.push_back(std::move(nested_type));
  return {};
}

const void* type_data::find_capability(type_id key) const noexcept {
  if (!key) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const cap::detail::capability_data& capability : value->capabilities) {
    if (capability.key == key) {
      return capability.data;
    }
  }

  return nullptr;
}

bool type_data::contains_capability(type_id key) const noexcept {
  return find_capability(key) != nullptr;
}

error type_data::add_owned_capability(
    type_id key, memory::unique_ptr<cap::detail::owned_capability_base> capability) {
  if (!key || capability == nullptr || capability->data() == nullptr) {
    return {registration_errc::invalid_argument};
  }

  if (contains_capability(key)) {
    return {registration_errc::duplicate_component};
  }

  cap::detail::capability_data data{};
  data.key = key;
  data.data = capability->data();
  data.owned = std::move(capability);
  ensure_details().capabilities.push_back(std::move(data));
  return {};
}

error extension_entry::apply(type_data& record, build_diagnostic& location) {
  location.property = property;
  if (auto* annotation = std::get_if<metadata_entry>(&payload)) {
    location.annotation = annotation->id;
    auto* member = property ? record.mutable_find_property_ptr(property) : nullptr;
    if (property && !member)
      return registration_errc::invalid_field;
    auto& entries = (member ? member->mutable_metadata() : record.annotations()).entries_;
    if (std::ranges::find(entries, annotation->id, &metadata_entry::id) != entries.end())
      return registration_errc::duplicate_component;
    entries.push_back(std::move(*annotation));
  } else {
    auto& binding = std::get<cap::detail::capability_data>(payload);
    location.capability = binding.key;
    if (record.contains_capability(binding.key))
      return registration_errc::duplicate_component;
    record.ensure_details().capabilities.push_back(std::move(binding));
  }
  return {};
}

void extension_entry::undo(type_data& record) noexcept {
  if (auto* annotation = std::get_if<metadata_entry>(&payload)) {
    auto& entries = (property ? record.mutable_find_property_ptr(property)->mutable_metadata()
                              : record.annotations())
                        .entries_;
    *annotation = std::move(entries.back());
    entries.pop_back();
  } else {
    auto& bindings = record.ensure_details().capabilities;
    std::get<cap::detail::capability_data>(payload) = std::move(bindings.back());
    bindings.pop_back();
  }
}
} // namespace caors::meta::detail
