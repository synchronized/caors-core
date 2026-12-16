// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/core/erased_storage.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/error.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/value/any.h"
#include "caors/meta/value/any_ref.h"

#include <optional>

namespace caors::meta {
struct property_permissions;
struct property_write_options;
}

namespace caors::meta::detail {

/** @brief 对象地址已调整到声明类。state 仅供模块全局变量使用。 */
struct property_ops {
  std::optional<any> (*convert)(type expected, const any& source, property_write_options options){};
  type (*owner)(const registry*){};
  type (*value)(const registry*);
  const void* (*borrow_const)(const void* state, const void* object){};
  void* (*borrow_mutable)(const void* state, void* object){};
  result<any> (*read)(const void* state, const void* object, type native,
                      caors::memory_resource*){};
  result<void> (*set_copy)(const void* state, void* object, const void* source){};
  result<void> (*set_move)(const void* state, void* object, void* source){};
};

enum class property_storage_kind { member, accessor, global };

/** @brief 属性声明拥有擦除状态和元数据。注册阶段写入，冻结后的句柄借用只读记录。 */
struct property_record final {
  string_name name{};
  const property_ops* ops{};
  caors::erased_storage state{};
  caors::unique_ptr<metadata_set> metadata{};
  std::size_t offset{};
  property_storage_kind kind = property_storage_kind::accessor;
  bool mutable_borrow{};

  property_record() = default;
  property_record(string_name field_name, const property_ops& operations,
                property_storage_kind storage, bool borrow_mutable,
                caors::memory_resource* resource, std::size_t member_offset = 0)
      : name(field_name), ops(&operations),
        state(resource ? *resource : caors::default_resource()), offset(member_offset),
        kind(storage), mutable_borrow(borrow_mutable) {}

  template <typename State>
  property_record(string_name field_name, const property_ops& operations,
                property_storage_kind storage, bool borrow_mutable,
                caors::memory_resource* resource, State payload, std::size_t member_offset)
      : property_record(field_name, operations, storage, borrow_mutable, resource, member_offset) {
    state.emplace<State>(std::move(payload));
  }

  bool valid() const noexcept { return name && ops && ops->value(nullptr); }
  [[nodiscard]] error enable_mutable_borrow() noexcept {
    if (!ops || !ops->borrow_mutable || mutable_borrow)
      return registration_errc::invalid_field;
    mutable_borrow = true;
    return {};
  }

  metadata_set& ensure_metadata() {
    if (!metadata)
      metadata = caors::make_unique<metadata_set>(&state.resource(), state.resource());
    return *metadata;
  }

  bool writable() const noexcept {
    return ops && (ops->set_copy || ops->set_move || mutable_borrow);
  }
  property_permissions permissions(type native) const noexcept;
  const void* data(const void* object) const {
    return ops->borrow_const && (object || kind == property_storage_kind::global)
               ? ops->borrow_const(state.data(), object)
               : nullptr;
  }
  void* mutable_data(void* object) const {
    return mutable_borrow && (object || kind == property_storage_kind::global)
               ? ops->borrow_mutable(state.data(), object)
               : nullptr;
  }
  result<any> read(const void* object, type native,
                   caors::memory_resource* resource = nullptr) const;
  result<void> set_copy(void* object, const void* source, type native) const;
  result<void> set_move(void* object, void* source, type native) const;
};

} // namespace caors::meta::detail
