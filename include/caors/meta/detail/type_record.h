// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_TYPE_RECORD_H_
#define CAORS_META_DETAIL_TYPE_RECORD_H_

#include "caors/base/string_name.h"
#include "caors/base/type_id.h"
#include "caors/base/error.h"
#include "caors/meta/detail/capability_data.h"
#include "caors/meta/detail/parent_cast_ops.h"
#include "caors/meta/detail/static_type_record_fwd.h"
#include "caors/meta/metadata.h"
#include "caors/meta/metadata_set.h"
#include "caors/meta/type.h"
#include "caors/meta/value_ops.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace caors::meta::detail {

class registry_state;
class method_record;
class method_set_record;
class property_record;
struct type_details;
struct wrapper_storage;

/** @brief 类型候选中方法集及其具体重载的局部下标。 */
struct method_position {
  std::size_t group{};
  std::size_t overload{};
};

/** @brief 类型语义中引用的另一个 C++ 类型。 */
struct type_relation {
  type_id id{};
  const type_record* fallback = nullptr;

  [[nodiscard]] constexpr bool valid() const noexcept { return id && fallback != nullptr; }
};

/** @brief C++ 类型的运行期语义摘要。 */
struct type_semantics {
  type_kind kind = type_kind::value;
  wrapper_semantics wrapper = wrapper_semantics::none;
  type_relation key_type{};
  type_relation value_type{};
  bool indirect = false;
  bool nullable = false;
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
class CAORS_API type_record {
public:
  type_record() = default;
  type_record(type_id id, string_name name = {}, caors::guid guid = caors::guid::nil(),
              type_id parent_id = type_id::invalid(), memory::memory_resource* resource = nullptr);
  type_record(type_id id, string_name name, caors::guid guid, value_storage_ops value,
              type_semantics semantics, const wrapper_storage* wrapper,
              const capability_entry* static_capabilities, std::size_t static_capability_count,
              bool registered) noexcept;
  type_record(const type_record& other) = delete;
  type_record& operator=(const type_record& other) = delete;
  type_record(type_record&&) noexcept;
  type_record& operator=(type_record&&) noexcept;
  ~type_record();

  [[nodiscard]] constexpr type_id id() const noexcept { return id_; }
  [[nodiscard]] constexpr string_name name() const noexcept { return name_; }
  [[nodiscard]] constexpr caors::guid guid() const noexcept { return guid_; }
  [[nodiscard]] type_id parent_id() const noexcept;
  [[nodiscard]] constexpr const value_storage_ops& value_ops() const noexcept { return value_; }
  [[nodiscard]] constexpr const type_semantics& semantics() const noexcept { return semantics_; }
  [[nodiscard]] constexpr const wrapper_storage* inline_wrapper_storage() const noexcept {
    return wrapper_;
  }
  [[nodiscard]] const parent_cast_ops* parent_cast() const noexcept;

  [[nodiscard]] constexpr bool valid() const noexcept { return static_cast<bool>(id_); }
  [[nodiscard]] constexpr bool registered() const noexcept { return valid() && registered_; }
  [[nodiscard]] constexpr memory::memory_resource* resource() const noexcept { return resource_; }
  [[nodiscard]] bool static_model_matches(const type_record& other) const noexcept;

  /** @brief 将记录拥有的动态存储迁移到指定注册表资源。 */
  void rebind_resource(memory::memory_resource* resource);

  constexpr void set_name(string_name name) noexcept { name_ = name; }
  constexpr void set_guid(caors::guid guid) noexcept { guid_ = guid; }
  void set_parent_id(type_id parent_id);
  void set_static_data(const type_record& source) noexcept;
  void set_parent_cast(parent_cast_ops cast);

  [[nodiscard]] bool members_valid() const noexcept;
  [[nodiscard]] std::span<const native_construction> constructions() const noexcept;
  [[nodiscard]] std::optional<std::size_t> add_construction(native_construction&& signature);
  [[nodiscard]] metadata_set& construction_metadata(std::size_t index);
  [[nodiscard]] const metadata_set& metadata() const noexcept;
  [[nodiscard]] metadata_set& annotations();
  void set_metadata(meta::metadata_key key, meta::metadata_value value);
  [[nodiscard]] std::size_t property_count() const noexcept;
  [[nodiscard]] const property_record* property_at(std::size_t index) const noexcept;
  [[nodiscard]] const property_record* find_property_ptr(string_name name) const noexcept;
  [[nodiscard]] property_record* mutable_find_property_ptr(string_name name) noexcept;
  void add_property(property_record property);
  [[nodiscard]] std::size_t method_count() const noexcept;
  [[nodiscard]] const method_set_record* method_at(std::size_t index) const noexcept;
  [[nodiscard]] const method_set_record* find_method_ptr(string_name name) const noexcept;
  [[nodiscard]] method_set_record* mutable_find_method_ptr(string_name name) noexcept;
  [[nodiscard]] std::optional<method_position> add_method_overload(method_record method);
  [[nodiscard]] std::size_t nested_type_count() const noexcept;
  [[nodiscard]] const nested_type_data* nested_type_at(std::size_t index) const noexcept;
  [[nodiscard]] const nested_type_data* find_nested_type_ptr(string_name name) const noexcept;
  [[nodiscard]] bool contains_nested_type(type_id id) const noexcept;
  [[nodiscard]] error add_nested_type(nested_type_data nested_type);
  [[nodiscard]] const void* find_capability(capability_key key) const noexcept;
  [[nodiscard]] const void* find_static_capability(capability_key key) const noexcept;
  [[nodiscard]] bool contains_capability(capability_key key) const noexcept;
  [[nodiscard]] std::size_t capability_count() const noexcept;
  [[nodiscard]] error add_capability(capability_key key, const void* capability);
  [[nodiscard]] error add_owned_capability(capability_key key,
                                           memory::unique_ptr<owned_capability_base> capability);

private:
  [[nodiscard]] type_details& ensure_details();
  [[nodiscard]] const type_details* details() const noexcept { return details_; }

  type_id id_{};
  string_name name_{};
  caors::guid guid_{};
  value_storage_ops value_{};
  type_semantics semantics_{};
  const wrapper_storage* wrapper_{};
  const capability_entry* static_capabilities_ = nullptr;
  std::size_t static_capability_count_ = 0;
  bool registered_ = false;
  memory::memory_resource* resource_ = &memory::process_resource();
  type_details* details_ = nullptr;
};

/** @brief 创建基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_record make_type_record(string_name name,
                                           type_id parent_id = type_id::invalid()) noexcept {
  return type_record{runtime_type_of<T>(), name, caors::guid::nil(), parent_id};
}

/** @brief 创建带稳定 GUID 的基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_record make_type_record(string_name name, caors::guid guid,
                                           type_id parent_id = type_id::invalid()) noexcept {
  return type_record{runtime_type_of<T>(), name, guid, parent_id};
}

/** @brief 创建基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_record make_type_record(std::string_view name,
                                           type_id parent_id = type_id::invalid()) {
  return make_type_record<T>(string_name{name}, parent_id);
}

/** @brief 创建带稳定 GUID 的基础元类型注册描述。 */
template <typename T>
[[nodiscard]] type_record make_type_record(std::string_view name, caors::guid guid,
                                           type_id parent_id = type_id::invalid()) {
  return make_type_record<T>(string_name{name}, guid, parent_id);
}

} // namespace caors::meta::detail

#endif
