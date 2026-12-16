// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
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
  void* (*borrow)(const void* state, void* object){};
  result<any> (*read)(const void* state, const void* object, type native,
                      caors::memory_resource*){};
  result<void> (*set_copy)(const void* state, void* object, const void* source){};
  result<void> (*set_move)(const void* state, void* object, void* source){};
};

enum class property_storage_kind { member, accessor, global };

/** @brief 属性声明借用模块全局地址，拥有元数据。注册阶段写入，冻结后的句柄借用只读记录。 */
struct property_record final {
  string_name name{};
  const property_ops* ops{};
  std::size_t offset{};
  property_storage_kind kind = property_storage_kind::accessor;
  bool allows_mutable_borrow{};

  property_record() = default;
  property_record(string_name field_name, const property_ops& operations,
                  property_storage_kind storage, bool writable_borrow,
                  caors::memory_resource* resource, std::size_t member_offset = 0,
                  const void* global = nullptr)
      : name(field_name), ops(&operations), offset(member_offset), kind(storage),
        allows_mutable_borrow(writable_borrow), global_(global),
        resource_(resource ? resource : &caors::default_resource()) {}

  bool valid() const noexcept { return name && ops && ops->value(nullptr); }
  [[nodiscard]] error enable_mutable_borrow() noexcept {
    if (!ops || !ops->borrow || allows_mutable_borrow)
      return registration_errc::invalid_field;
    allows_mutable_borrow = true;
    return {};
  }

  [[nodiscard]] const metadata_set& metadata() const noexcept {
    return metadata_ ? *metadata_ : empty_metadata_set();
  }

  [[nodiscard]] metadata_set& ensure_metadata() {
    if (!metadata_)
      metadata_ = caors::make_unique<metadata_set>(resource_, *resource_);
    return *metadata_;
  }

  bool writable() const noexcept {
    return ops && (ops->set_copy || ops->set_move || allows_mutable_borrow);
  }
  property_permissions permissions(type native) const noexcept;
  const void* borrow_const(const void* object) const {
    return ops->borrow_const && (object || kind == property_storage_kind::global)
               ? ops->borrow_const(global_, object)
               : nullptr;
  }
  void* borrow(void* object) const {
    return allows_mutable_borrow && (object || kind == property_storage_kind::global)
               ? ops->borrow(global_, object)
               : nullptr;
  }
  result<any> read(const void* object, type native,
                   caors::memory_resource* resource = nullptr) const;
  result<void> set_copy(void* object, const void* source, type native) const;
  result<void> set_move(void* object, void* source, type native) const;

private:
  friend class type_editor;
  // 仅用于撤销已成功追加的属性注解，不允许在回滚中分配。
  [[nodiscard]] metadata_set& existing_metadata() noexcept { return *metadata_; }

  const void* global_ = nullptr;
  caors::memory_resource* resource_ = &caors::default_resource();
  caors::unique_ptr<metadata_set> metadata_;
};

} // namespace caors::meta::detail
