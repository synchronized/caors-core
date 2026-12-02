// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type_record.h"
#include "caors/meta/annotated_construction.h"
#include "caors/meta/detail/keyed_storage.h"
#include "caors/meta/detail/sequence_storage.h"
#include "caors/meta/error.h"

#include "caors/core/containers.h"
#include "caors/memory/resource.h"
#include "caors/meta/detail/method_record.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/metadata.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace caors::meta::detail {

struct type_details {
  explicit type_details(memory::memory_resource* resource)
      : annotations(*resource), properties(memory::allocator<property_record>{resource}),
        methods(memory::allocator<method_set_record>{resource}),
        constructions(memory::allocator<native_construction>{resource}),
        nested_types(memory::allocator<nested_type_data>{resource}),
        capabilities(memory::allocator<capability_data>{resource}) {}

  type_id parent_id{};
  parent_cast_ops parent_cast{};
  metadata_set annotations;
  vector<property_record> properties{};
  vector<method_set_record> methods{};
  vector<native_construction> constructions;
  vector<nested_type_data> nested_types{};
  vector<capability_data> capabilities{};
};

type_record::type_record(type_id id, string_name name, type_guid guid, type_id parent_id,
                         memory::memory_resource* resource)
    : id_(id), name_(name), guid_(guid), registered_(true),
      resource_(resource != nullptr ? resource : &memory::process_resource()),
      details_(memory::make<type_details>(resource_, resource_)) {
  details_->parent_id = parent_id;
}

type_record::type_record(type_id id, string_name name, type_guid guid, value_storage_ops value,
                         type_semantics semantics, builtin_ops builtin,
                         const capability_entry* static_capabilities,
                         std::size_t static_capability_count, bool registered) noexcept
    : id_(id), name_(name), guid_(guid), value_(value), semantics_(semantics), builtin_(builtin),
      static_capabilities_(static_capabilities), static_capability_count_(static_capability_count),
      registered_(registered) {}

type_record::type_record(type_record&& other) noexcept
    : id_(other.id_), name_(other.name_), guid_(other.guid_), value_(other.value_),
      semantics_(other.semantics_), builtin_(other.builtin_),
      static_capabilities_(other.static_capabilities_),
      static_capability_count_(other.static_capability_count_), registered_(other.registered_),
      resource_(other.resource_), details_(std::exchange(other.details_, nullptr)) {}

type_record& type_record::operator=(type_record&& other) noexcept {
  if (this != &other) {
    if (details_ != nullptr) {
      memory::destroy(details_, resource_);
    }
    id_ = other.id_;
    name_ = other.name_;
    guid_ = other.guid_;
    value_ = other.value_;
    semantics_ = other.semantics_;
    builtin_ = other.builtin_;
    static_capabilities_ = other.static_capabilities_;
    static_capability_count_ = other.static_capability_count_;
    registered_ = other.registered_;
    resource_ = other.resource_;
    details_ = std::exchange(other.details_, nullptr);
  }
  return *this;
}

type_record::~type_record() {
  if (details_ != nullptr) {
    memory::destroy(details_, resource_);
  }
}

void type_record::rebind_resource(memory::memory_resource* resource) {
  memory::memory_resource* resolved = resource != nullptr ? resource : &memory::process_resource();
  if (resolved == resource_) {
    return;
  }

  if (details_ == nullptr) {
    resource_ = resolved;
    return;
  }

  auto replacement = memory::make_unique<type_details>(resolved, resolved);
  replacement->parent_id = details_->parent_id;
  replacement->parent_cast = details_->parent_cast;

  // 命名表随记录重建到目标资源，其余原生注解保留各自载荷的资源与移动语义。
  auto& source = details_->annotations;
  auto& target = replacement->annotations;
  target.entries_.reserve(source.entries_.size());
  if (const auto* named = source.find<meta::metadata_map>()) {
    (void)target.emplace<meta::metadata_map>(*named, meta::metadata_map::allocator_type{resolved});
  }
  replacement->properties.insert(replacement->properties.end(),
                                 std::make_move_iterator(details_->properties.begin()),
                                 std::make_move_iterator(details_->properties.end()));
  replacement->methods.insert(replacement->methods.end(),
                              std::make_move_iterator(details_->methods.begin()),
                              std::make_move_iterator(details_->methods.end()));
  replacement->constructions.insert(replacement->constructions.end(),
                                    std::make_move_iterator(details_->constructions.begin()),
                                    std::make_move_iterator(details_->constructions.end()));
  replacement->nested_types.insert(replacement->nested_types.end(),
                                   std::make_move_iterator(details_->nested_types.begin()),
                                   std::make_move_iterator(details_->nested_types.end()));
  replacement->capabilities.insert(replacement->capabilities.end(),
                                   std::make_move_iterator(details_->capabilities.begin()),
                                   std::make_move_iterator(details_->capabilities.end()));

  for (auto& entry : source.entries_) {
    if (entry.id != runtime_type_of<meta::metadata_map>())
      target.entries_.push_back(std::move(entry));
  }
  memory::destroy(details_, resource_);
  details_ = replacement.release();
  resource_ = resolved;
}

bool type_record::static_model_matches(const type_record& other) const noexcept {
  if (!valid() || !other.valid() || id_ != other.id_ ||
      value_.layout.size != other.value_.layout.size ||
      value_.layout.alignment != other.value_.layout.alignment ||
      value_.traits.trivially_copyable != other.value_.traits.trivially_copyable ||
      value_.traits.trivially_destructible != other.value_.traits.trivially_destructible ||
      value_.traits.trivially_default_constructible !=
          other.value_.traits.trivially_default_constructible ||
      (value_.ops.default_construct != nullptr) !=
          (other.value_.ops.default_construct != nullptr) ||
      (value_.ops.clone != nullptr) != (other.value_.ops.clone != nullptr) ||
      (value_.ops.destroy != nullptr) != (other.value_.ops.destroy != nullptr) ||
      (value_.ops.assign != nullptr) != (other.value_.ops.assign != nullptr) ||
      (value_.ops.resource_construct != nullptr) !=
          (other.value_.ops.resource_construct != nullptr) ||
      (value_.ops.resource_destroy != nullptr) != (other.value_.ops.resource_destroy != nullptr) ||
      semantics_.kind != other.semantics_.kind || semantics_.wrapper != other.semantics_.wrapper ||
      semantics_.key_type.id != other.semantics_.key_type.id ||
      (semantics_.key_type.fallback != nullptr) !=
          (other.semantics_.key_type.fallback != nullptr) ||
      semantics_.value_type.id != other.semantics_.value_type.id ||
      (semantics_.value_type.fallback != nullptr) !=
          (other.semantics_.value_type.fallback != nullptr) ||
      semantics_.indirect != other.semantics_.indirect ||
      semantics_.nullable != other.semantics_.nullable ||
      builtin_.index() != other.builtin_.index() ||
      static_capability_count_ != other.static_capability_count_) {
    return false;
  }

  if (static_capability_count_ > 0 &&
      (static_capabilities_ == nullptr || other.static_capabilities_ == nullptr)) {
    return false;
  }

  for (std::size_t index = 0; index < static_capability_count_; ++index) {
    const capability_entry& lhs = static_capabilities_[index];
    const capability_entry& rhs = other.static_capabilities_[index];
    if (lhs.key != rhs.key || (lhs.data != nullptr) != (rhs.data != nullptr)) {
      return false;
    }
  }

  return true;
}

void type_record::set_static_data(const type_record& source) noexcept {
  value_ = source.value_;
  semantics_ = source.semantics_;
  builtin_ = source.builtin_;
  static_capabilities_ = source.static_capabilities_;
  static_capability_count_ = source.static_capability_count_;
}

type_details& type_record::ensure_details() {
  if (details_ == nullptr) {
    details_ = memory::make<type_details>(resource_, resource_);
  }
  return *details_;
}

type_id type_record::parent_id() const noexcept {
  const type_details* value = details();
  return value != nullptr ? value->parent_id : type_id::invalid();
}

const parent_cast_ops* type_record::parent_cast() const noexcept {
  const type_details* value = details();
  return value != nullptr && value->parent_cast.valid() ? &value->parent_cast : nullptr;
}

void type_record::set_parent_id(type_id parent_id) { ensure_details().parent_id = parent_id; }

void type_record::set_parent_cast(parent_cast_ops cast) { ensure_details().parent_cast = cast; }

bool type_record::members_valid() const noexcept {
  const type_details* value = details();
  if (value == nullptr) {
    return true;
  }

  for (const property_record& property : value->properties) {
    if (!property.valid()) {
      return false;
    }
  }

  for (const method_set_record& method_set : value->methods) {
    if (!method_set.valid()) {
      return false;
    }
  }

  for (const nested_type_data& nested_type : value->nested_types) {
    if (!nested_type.valid()) {
      return false;
    }
  }

  for (const capability_data& capability : value->capabilities) {
    if (!capability.valid()) {
      return false;
    }
  }

  return true;
}

std::span<const native_construction> type_record::constructions() const noexcept {
  return details_ ? std::span<const native_construction>{details_->constructions}
                  : std::span<const native_construction>{};
}

metadata_set& type_record::construction_metadata(std::size_t index) {
  return details_->constructions.at(index).metadata_;
}

std::optional<std::size_t> type_record::add_construction(native_construction&& signature) {
  auto& entries = ensure_details().constructions;
  for (const auto& entry : entries) {
    if (entry.source() != signature.source())
      continue;
    // 工厂以具体函数的调用入口区分，构造函数以参数类型及传递方式区分。
    const bool duplicate = entry.source() == construction_source::factory
                               ? entry.invoke_ == signature.invoke_
                               : std::ranges::equal(entry.parameters(), signature.parameters());
    if (duplicate)
      return std::nullopt;
  }
  const auto index = entries.size();
  signature.index_ = index;
  entries.push_back(std::move(signature));
  return index;
}

const metadata_set& type_record::metadata() const noexcept {
  return details_ ? details_->annotations : empty_metadata_set();
}

metadata_set& type_record::annotations() { return ensure_details().annotations; }

void type_record::set_metadata(meta::metadata_key key, meta::metadata_value value) {
  set_named_metadata(annotations(), key, std::move(value), resource_);
}

std::size_t type_record::property_count() const noexcept {
  const type_details* value = details();
  return value != nullptr ? value->properties.size() : 0;
}

const property_record* type_record::property_at(std::size_t index) const noexcept {
  const type_details* value = details();
  return value != nullptr && index < value->properties.size() ? &value->properties[index] : nullptr;
}

const property_record* type_record::find_property_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  const type_details* value = details();
  if (value == nullptr) {
    return nullptr;
  }
  for (const property_record& property : value->properties) {
    if (property.name() == name) {
      return &property;
    }
  }

  return nullptr;
}

property_record* type_record::mutable_find_property_ptr(base::string_name name) noexcept {
  if (!name) {
    return nullptr;
  }

  for (property_record& property : ensure_details().properties) {
    if (property.name() == name) {
      return &property;
    }
  }

  return nullptr;
}

void type_record::add_property(property_record property) {
  ensure_details().properties.push_back(std::move(property));
}

std::size_t type_record::method_count() const noexcept {
  const type_details* value = details();
  return value != nullptr ? value->methods.size() : 0;
}

const method_set_record* type_record::method_at(std::size_t index) const noexcept {
  const type_details* value = details();
  return value != nullptr && index < value->methods.size() ? &value->methods[index] : nullptr;
}

const method_set_record* type_record::find_method_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  const type_details* value = details();
  if (value == nullptr) {
    return nullptr;
  }
  for (const method_set_record& method_set : value->methods) {
    if (method_set.name() == name) {
      return &method_set;
    }
  }

  return nullptr;
}

method_set_record* type_record::mutable_find_method_ptr(base::string_name name) noexcept {
  if (!name) {
    return nullptr;
  }

  for (method_set_record& method_set : ensure_details().methods) {
    if (method_set.name() == name) {
      return &method_set;
    }
  }

  return nullptr;
}

std::optional<method_position> type_record::add_method_overload(method_record method) {
  if (!method.valid())
    return std::nullopt;

  auto& groups = ensure_details().methods;
  for (std::size_t i = 0; i < groups.size(); ++i) {
    if (groups[i].name() == method.name()) {
      const auto overload = groups[i].add_overload(std::move(method));
      if (!overload)
        return std::nullopt;
      return method_position{i, *overload};
    }
  }

  method_set_record group{method.name(), resource_};
  const auto overload = group.add_overload(std::move(method));
  if (!overload)
    return std::nullopt;
  groups.push_back(std::move(group));
  return method_position{groups.size() - 1, *overload};
}

std::size_t type_record::nested_type_count() const noexcept {
  const type_details* value = details();
  return value != nullptr ? value->nested_types.size() : 0;
}

const nested_type_data* type_record::nested_type_at(std::size_t index) const noexcept {
  const type_details* value = details();
  return value != nullptr && index < value->nested_types.size() ? &value->nested_types[index]
                                                                : nullptr;
}

const nested_type_data* type_record::find_nested_type_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  const type_details* value = details();
  if (value == nullptr) {
    return nullptr;
  }
  for (const nested_type_data& nested_type : value->nested_types) {
    if (nested_type.name == name) {
      return &nested_type;
    }
  }

  return nullptr;
}

bool type_record::contains_nested_type(type_id id) const noexcept {
  if (!id) {
    return false;
  }

  const type_details* value = details();
  if (value == nullptr) {
    return false;
  }
  for (const nested_type_data& nested_type : value->nested_types) {
    if (nested_type.nested_type == id) {
      return true;
    }
  }

  return false;
}

error type_record::add_nested_type(nested_type_data nested_type) {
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

const void* type_record::find_capability(capability_key key) const noexcept {
  if (!key) {
    return nullptr;
  }

  const type_details* value = details();
  if (value == nullptr) {
    return nullptr;
  }
  for (const capability_data& capability : value->capabilities) {
    if (capability.key == key) {
      return capability.data;
    }
  }

  return nullptr;
}

const void* type_record::find_static_capability(capability_key key) const noexcept {
  if (!key) {
    return nullptr;
  }

  if (key == capability_key_of<value_storage_ops>()) {
    return value_.valid() ? &value_ : nullptr;
  }

#define CAORS_FIND_BUILTIN_OPS(Ops)                                                                \
  if (key == capability_key_of<Ops>()) {                                                           \
    const auto* value = std::get_if<const Ops*>(&builtin_);                                        \
    return value != nullptr ? *value : nullptr;                                                    \
  }

  CAORS_FIND_BUILTIN_OPS(scalar_ops)
  CAORS_FIND_BUILTIN_OPS(indirect_ops)
  CAORS_FIND_BUILTIN_OPS(sequence_storage)
  CAORS_FIND_BUILTIN_OPS(keyed_storage)
  CAORS_FIND_BUILTIN_OPS(pair_ops)
  CAORS_FIND_BUILTIN_OPS(tuple_ops)

#undef CAORS_FIND_BUILTIN_OPS

  for (std::size_t index = 0; index < static_capability_count_; ++index) {
    const capability_entry& entry = static_capabilities_[index];
    if (entry.key == key && entry.data != nullptr) {
      return entry.data;
    }
  }

  return nullptr;
}

bool type_record::contains_capability(capability_key key) const noexcept {
  return find_capability(key) != nullptr;
}

std::size_t type_record::capability_count() const noexcept {
  const type_details* value = details();
  return value != nullptr ? value->capabilities.size() : 0;
}

error type_record::add_capability(capability_key key, const void* capability) {
  if (!key || capability == nullptr) {
    return {registration_errc::invalid_argument};
  }

  if (contains_capability(key)) {
    return {registration_errc::duplicate_component};
  }

  capability_data data{};
  data.key = key;
  data.data = capability;
  ensure_details().capabilities.push_back(std::move(data));
  return {};
}

error type_record::add_owned_capability(capability_key key,
                                        memory::unique_ptr<owned_capability_base> capability) {
  if (!key || capability == nullptr || capability->data() == nullptr) {
    return {registration_errc::invalid_argument};
  }

  if (contains_capability(key)) {
    return {registration_errc::duplicate_component};
  }

  capability_data data{};
  data.key = key;
  data.data = capability->data();
  data.owned = std::move(capability);
  ensure_details().capabilities.push_back(std::move(data));
  return {};
}

} // namespace caors::meta::detail
