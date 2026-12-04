// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/erased_storage.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/detail/property/ops.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/value/any_ref.h"

namespace caors::meta::detail {

enum class property_storage_kind { member, accessor, global };

struct property_storage_info {
  property_storage_kind kind;
  std::size_t offset;
  type value_type;
  bool writable;
  bool const_borrow;
  bool mutable_borrow;
  bool has_setter;
  bool copy_setter;
  bool move_setter;
  bool has_getter;
};

/** @brief 属性声明拥有运行时绑定状态与注解，操作表由注册模块提供。 */
class property_record final {
public:
  property_record() = default;
  property_record(string_name name, const property_ops& ops, property_storage_kind kind,
                  bool mutable_borrow, memory_resource* resource, std::size_t offset = 0)
      : name_(name), ops_(&ops), state_(resource ? *resource : memory::process_resource()),
        offset_(offset), kind_(kind), mutable_borrow_(mutable_borrow) {}

  template <typename State>
  property_record(string_name name, const property_ops& ops, property_storage_kind kind,
                  bool mutable_borrow, memory_resource* resource, State state, std::size_t offset)
      : property_record(name, ops, kind, mutable_borrow, resource, offset) {
    state_.emplace<State>(std::move(state));
  }

  bool valid() const noexcept { return name_ && ops_ && get_type(); }
  string_name name() const noexcept { return name_; }
  bool enable_mutable_borrow() noexcept {
    if (!ops_ || !ops_->borrow_mutable || mutable_borrow_)
      return false;
    mutable_borrow_ = true;
    return true;
  }
  const metadata_set& metadata() const noexcept {
    return metadata_ ? *metadata_ : empty_metadata_set();
  }
  metadata_set& mutable_metadata() {
    if (!metadata_)
      metadata_ = memory::make_unique<metadata_set>(&state_.resource(), state_.resource());
    return *metadata_;
  }
  type get_owner_type() const noexcept {
    return ops_ && ops_->owner ? ops_->owner(nullptr) : type{};
  }
  type get_type() const noexcept { return ops_ ? ops_->value(nullptr) : type{}; }
  bool writable() const noexcept {
    return ops_ && (ops_->set_copy || ops_->set_move || mutable_borrow_);
  }
  std::size_t offset() const noexcept { return offset_; }
  property_storage_info storage_info(const registry* context = nullptr) const noexcept {
    return {kind_,
            offset_,
            ops_->value(context),
            writable(),
            ops_->borrow_const != nullptr,
            mutable_borrow_,
            ops_->set_copy || ops_->set_move,
            ops_->set_copy != nullptr,
            ops_->set_move != nullptr,
            ops_->read || ops_->borrow_const};
  }
  const void* data(const void* object) const {
    return ops_->borrow_const && (object || kind_ == property_storage_kind::global)
               ? ops_->borrow_const(state_.data(), object)
               : nullptr;
  }
  void* mutable_data(void* object) const {
    return mutable_borrow_ && (object || kind_ == property_storage_kind::global)
               ? ops_->borrow_mutable(state_.data(), object)
               : nullptr;
  }
  result<any> read(const void* object, type native, memory_resource* resource) const {
    if (object || kind_ == property_storage_kind::global) {
      if (ops_->read)
        return ops_->read(state_.data(), object, native, resource);
      if (const void* ref = data(object)) {
        auto value = any::copy_from_raw(native, ref, resource);
        if (value)
          return value;
      }
    }
    return unexpected{error{registration_errc::invalid_field}};
  }
  any get_value(const void* object, type native, memory_resource* resource = nullptr) const {
    auto value = read(object, native, resource);
    return value ? std::move(*value) : any{};
  }
  any_ref get_ref(type native, const void* object) const {
    return any_ref_access::from_erased(native, data(object), false);
  }
  any_ref get_ref(type native, void* object) const {
    if (auto* address = mutable_data(object))
      return any_ref_access::from_erased(native, address, true);
    return get_ref(native, static_cast<const void*>(object));
  }
  result<void> set_copy(void* object, const void* source, type native) const {
    if (ops_->set_copy)
      return ops_->set_copy(state_.data(), object, source);
    if (!ops_->set_move) {
      if (auto* dest = mutable_data(object))
        if (auto* ops = native.native_ops();
            ops && ops->copy_assign && (dest == source || ops->copy_assign(dest, source)))
          return {};
    }
    return unexpected{error{registration_errc::invalid_field}};
  }
  result<void> set_move(void* object, void* source, type native) const {
    if (ops_->set_move)
      return ops_->set_move(state_.data(), object, source);
    if (!ops_->set_copy) {
      if (auto* dest = mutable_data(object))
        if (auto* ops = native.native_ops();
            ops && ops->move_assign && ops->move_assign(dest, source))
          return {};
    }
    return unexpected{error{registration_errc::invalid_field}};
  }
  bool try_set_value(void* object, const any& source) const {
    if ((!object && kind_ != property_storage_kind::global) || !source ||
        source.get_type().id() != get_type().id())
      return false;
    return static_cast<bool>(set_copy(object, source.data(), source.get_type()));
  }

private:
  string_name name_{};
  const property_ops* ops_{};
  core::erased_storage state_{};
  memory::unique_ptr<metadata_set> metadata_{};
  std::size_t offset_{};
  property_storage_kind kind_ = property_storage_kind::accessor;
  bool mutable_borrow_{};
};

} // namespace caors::meta::detail
