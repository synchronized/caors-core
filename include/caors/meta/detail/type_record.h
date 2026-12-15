// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_id.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/detail/type/descriptor_fwd.h"
#include "caors/meta/detail/type/parent_cast_ops.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace caors::meta::detail {

class registry_state;
struct construction_record;
struct method_record;
class overload_set_record;
struct property_record;
struct type_details;

/** @brief 类型候选中方法集及其具体重载的局部下标。 */
struct method_position {
  std::size_t group{};
  std::size_t overload{};
};

/** @brief 注册类型内部声明的嵌套类型关系。 */
struct nested_type_record {
  string_name name{};
  type_id nested_type{};

  [[nodiscard]] constexpr bool valid() const noexcept { return name && nested_type; }
};

/**
 * @brief 原生描述内嵌的默认记录或注册表拥有的登记记录。
 *
 * 类型注册 builder 会在调用模块中构造临时记录，因此共享库构建必须导出其非模板操作。登记记录
 * 由 CAORS runtime 接管，调用方不应直接依赖该 detail 类型。
 */
struct CAORS_API type_record {
  const type_descriptor* descriptor = nullptr;
  type_id id{};
  string_name name{};
  stable_type_id stable_id{};

  type_record() noexcept = default;
  type_record(type_id type_key, string_name type_name, caors::memory_resource* resource = nullptr);
  type_record(const type_record& other) = delete;
  type_record& operator=(const type_record& other) = delete;
  type_record(type_record&&) noexcept;
  type_record& operator=(type_record&&) noexcept;
  ~type_record();

  [[nodiscard]] std::span<const parent_cast_ops> bases() const noexcept;

  [[nodiscard]] constexpr bool valid() const noexcept { return static_cast<bool>(id); }
  [[nodiscard]] constexpr caors::memory_resource* resource() const noexcept { return resource_; }

  [[nodiscard]] bool members_valid() const noexcept;
  /** @brief 在访问注册表前检查完整记录及基类转换。 */
  [[nodiscard]] error validate() const noexcept;
  [[nodiscard]] std::span<const construction_record> construction_records() const noexcept;
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  [[nodiscard]] std::span<const property_record> properties() const noexcept;
  [[nodiscard]] const property_record* find_property_ptr(string_name property_name) const noexcept;
  [[nodiscard]] std::span<const overload_set_record> methods() const noexcept;
  [[nodiscard]] const overload_set_record* find_method_ptr(string_name method_name) const noexcept;
  [[nodiscard]] std::span<const nested_type_record> nested_types() const noexcept;
  [[nodiscard]] const nested_type_record*
  find_nested_type_ptr(string_name nested_name) const noexcept;
  [[nodiscard]] bool contains_nested_type(type_id nested_id) const noexcept;
  [[nodiscard]] const void* find_capability(type_id key) const noexcept;
  [[nodiscard]] bool contains_capability(type_id key) const noexcept;

private:
  friend struct type_descriptor;
  // 默认记录只借用静态描述，不解析名称、不取得注册代资源。
  type_record(const type_descriptor* native, type_id key, stable_type_id stable) noexcept
      : descriptor(native), id(key), stable_id(stable), resource_(nullptr) {}

  template <typename T> friend class type_draft;
  friend struct extension_entry;
  friend class extension_transaction;
  friend class type_store;

  /** @brief 将记录拥有的动态存储迁移到指定注册表资源。 */
  void rebind_resource(caors::memory_resource* resource);

  [[nodiscard]] error add_base(parent_cast_ops base);
  [[nodiscard]] error set_static_data(const type_descriptor* fallback) noexcept;
  [[nodiscard]] result<std::size_t> add_construction(construction_record&& signature);
  [[nodiscard]] metadata_set& construction_metadata(std::size_t index);
  [[nodiscard]] metadata_set& annotations();
  [[nodiscard]] property_record* mutable_find_property_ptr(string_name property_name) noexcept;
  [[nodiscard]] property_record& property_at(std::size_t index);
  [[nodiscard]] result<std::size_t> add_property(property_record property);
  [[nodiscard]] method_record& method_at(method_position position);
  [[nodiscard]] result<method_position> add_method_overload(method_record method);
  [[nodiscard]] error add_nested_type(nested_type_record nested_type);
  [[nodiscard]] error
  add_owned_capability(type_id key,
                       caors::unique_ptr<cap::detail::owned_capability_base> capability);

  [[nodiscard]] type_details& ensure_details();

  caors::memory_resource* resource_ = &caors::default_resource();
  type_details* details_ = nullptr;
};

} // namespace caors::meta::detail
