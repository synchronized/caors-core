// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/identity/string_name.h"
#include "caors/identity/type_id.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/cap/detail/capability_storage.h"
#include "caors/meta/detail/type/parent_cast_ops.h"
#include "caors/meta/detail/type/descriptor.h"
#include "caors/meta/detail/type/descriptor_fwd.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace caors::meta::detail {

class registry_state;
struct construction_data;
struct method_data;
class overload_set_data;
struct property_data;
struct type_details;

/** @brief 类型候选中方法集及其具体重载的局部下标。 */
struct method_position {
  std::size_t group{};
  std::size_t overload{};
};

/** @brief 注册类型内部声明的嵌套类型关系。 */
struct nested_type_data {
  string_name name{};
  type_id nested_type{};

  [[nodiscard]] constexpr bool valid() const noexcept { return name && nested_type; }
};

/**
 * @brief 注册表内部保存的完整 meta 类型数据。
 *
 * 类型注册 builder 会在调用模块中构造临时记录，因此共享库构建必须导出其非模板操作。记录最终
 * 仍由 CAORS runtime 接管，调用方不应直接依赖该 detail 类型。
 */
struct CAORS_API type_data {
  type_id id{};
  string_name name{};
  caors::guid guid{};
  const type_descriptor* descriptor{};

  type_data() = default;
  type_data(type_id type_key, string_name type_name = {}, caors::guid type_guid = caors::guid::nil(),
              type_id parent_id = type_id::invalid(), memory::memory_resource* resource = nullptr);
  type_data(const type_data& other) = delete;
  type_data& operator=(const type_data& other) = delete;
  type_data(type_data&&) noexcept;
  type_data& operator=(type_data&&) noexcept;
  ~type_data();

  [[nodiscard]] std::span<const parent_cast_ops> bases() const noexcept;
  [[nodiscard]] error add_base(parent_cast_ops base);
  [[nodiscard]] type_id parent_id() const noexcept;
  [[nodiscard]] const parent_cast_ops* parent_cast() const noexcept;

  [[nodiscard]] constexpr bool valid() const noexcept { return static_cast<bool>(id); }
  [[nodiscard]] constexpr memory::memory_resource* resource() const noexcept { return resource_; }

  /** @brief 将记录拥有的动态存储迁移到指定注册表资源。 */
  void rebind_resource(memory::memory_resource* resource);

  void set_parent_id(type_id parent_id);
  void set_parent_cast(parent_cast_ops cast);

  [[nodiscard]] bool members_valid() const noexcept;
  /** @brief 在记录地址确定后生成连续的借用句柄，供整份候选发布。 */
  void prepare_construction_handles();
  [[nodiscard]] std::span<const construction> constructions() const noexcept;
  [[nodiscard]] std::optional<std::size_t> add_construction(construction_data&& signature);
  [[nodiscard]] metadata_set& construction_metadata(std::size_t index);
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  [[nodiscard]] metadata_set& annotations();
  [[nodiscard]] std::span<const property_data> properties() const noexcept;
  [[nodiscard]] const property_data* find_property_ptr(string_name property_name) const noexcept;
  [[nodiscard]] property_data* mutable_find_property_ptr(string_name property_name) noexcept;
  void add_property(property_data property);
  [[nodiscard]] std::span<const overload_set_data> methods() const noexcept;
  [[nodiscard]] const overload_set_data* find_method_ptr(string_name method_name) const noexcept;
  [[nodiscard]] std::optional<method_position> add_method_overload(method_data method);
  [[nodiscard]] std::span<const nested_type_data> nested_types() const noexcept;
  [[nodiscard]] const nested_type_data* find_nested_type_ptr(string_name nested_name) const noexcept;
  [[nodiscard]] bool contains_nested_type(type_id nested_id) const noexcept;
  [[nodiscard]] error add_nested_type(nested_type_data nested_type);
  [[nodiscard]] const void* find_capability(type_id key) const noexcept;
  [[nodiscard]] bool contains_capability(type_id key) const noexcept;
  [[nodiscard]] error
  add_owned_capability(type_id key,
                       memory::unique_ptr<cap::detail::owned_capability_base> capability);

private:
  friend struct extension_entry;
  [[nodiscard]] type_details& ensure_details();

  memory::memory_resource* resource_ = &memory::default_resource();
  type_details* details_ = nullptr;
};

/** @brief 创建基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_data make_type_data(string_name name,
                                           type_id parent_id = type_id::invalid()) noexcept {
  return type_data{type_id_of<T>(), name, caors::guid::nil(), parent_id};
}

/** @brief 创建带稳定 GUID 的基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_data make_type_data(string_name name, caors::guid guid,
                                           type_id parent_id = type_id::invalid()) noexcept {
  return type_data{type_id_of<T>(), name, guid, parent_id};
}

/** @brief 创建基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_data make_type_data(std::string_view name,
                                           type_id parent_id = type_id::invalid()) {
  return make_type_data<T>(string_name{name}, parent_id);
}

/** @brief 创建带稳定 GUID 的基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_data make_type_data(std::string_view name, caors::guid guid,
                                           type_id parent_id = type_id::invalid()) {
  return make_type_data<T>(string_name{name}, guid, parent_id);
}

} // namespace caors::meta::detail
