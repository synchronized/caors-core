// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_PENDING_TYPE_RECORD_H_
#define CAORS_META_DETAIL_PENDING_TYPE_RECORD_H_

#include "caors/meta/cap/binding.h"
#include "caors/meta/detail/method_record.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/error.h"
#include "caors/meta/metadata.h"
#include "caors/meta/property_constraints.h"

namespace caors::meta::detail {

/**
 * @brief 尚未发布的完整类型注册记录。
 *
 * builder 仅修改本类型；`validate()` 成功后由 registry 一次性取得内部 `type_record` 并发布。
 */
class pending_type_record final {
public:
  pending_type_record() = default;
  pending_type_record(type_id id, string_name name, memory::memory_resource* resource = nullptr)
      : data_(id, name, caors::guid::nil(), type_id::invalid(), resource) {}

  pending_type_record(const pending_type_record&) = delete;
  pending_type_record& operator=(const pending_type_record&) = delete;
  pending_type_record(pending_type_record&&) noexcept = default;
  pending_type_record& operator=(pending_type_record&&) noexcept = default;

  [[nodiscard]] constexpr type_id id() const noexcept { return data_.id(); }
  [[nodiscard]] constexpr memory::memory_resource* resource() const noexcept {
    return data_.resource();
  }
  [[nodiscard]] type_id parent_id() const noexcept { return data_.parent_id(); }

  constexpr void set_guid(caors::guid guid) noexcept { data_.set_guid(guid); }
  void set_parent_id(type_id parent_id) { data_.set_parent_id(parent_id); }
  [[nodiscard]] error set_static_data(const type_record* fallback) noexcept {
    if (fallback == nullptr || !fallback->valid() || fallback->id() != data_.id()) {
      return {registration_errc::invalid_type};
    }

    if (data_.name() && fallback->name() && data_.name() != fallback->name()) {
      return {registration_errc::inconsistent_type};
    }
    if (!data_.name()) {
      data_.set_name(fallback->name());
    }

    if (data_.guid() && fallback->guid() && data_.guid() != fallback->guid()) {
      return {registration_errc::inconsistent_type};
    }
    if (!data_.guid()) {
      data_.set_guid(fallback->guid());
    }

    data_.set_static_data(*fallback);
    return {};
  }
  void set_parent_cast(parent_cast_ops cast) { data_.set_parent_cast(cast); }

  [[nodiscard]] std::size_t property_count() const noexcept { return data_.property_count(); }
  [[nodiscard]] const property_record* property_at(std::size_t index) const noexcept {
    return data_.property_at(index);
  }
  [[nodiscard]] property_record* mutable_property_at(std::size_t index) noexcept {
    return const_cast<property_record*>(data_.property_at(index));
  }
  [[nodiscard]] const property_record* find_property_ptr(string_name name) const noexcept {
    return data_.find_property_ptr(name);
  }
  [[nodiscard]] error set_property_metadata(string_name name, metadata_key key,
                                            metadata_value value) {
    property_record* property = data_.mutable_find_property_ptr(name);
    if (property == nullptr || !key) {
      return {registration_errc::invalid_field};
    }
    property->set_metadata(key, std::move(value));
    return {};
  }
  template <property_constraint_entry C>
  [[nodiscard]] error set_property_constraint(string_name name, C&& entry) {
    auto* property = data_.mutable_find_property_ptr(name);
    if (!property)
      return registration_errc::invalid_field;
    return store_property_constraint(property->mutable_metadata(), std::forward<C>(entry), true);
  }
  /** @brief 返回待发布的本地属性元数据，继承属性由其声明类型持有。 */
  [[nodiscard]] metadata_set* property_annotations(string_name name) {
    auto* property = data_.mutable_find_property_ptr(name);
    return property ? &property->mutable_metadata() : nullptr;
  }
  void add_property(property_record property) { data_.add_property(std::move(property)); }

  [[nodiscard]] error set_method_metadata(string_name name, std::size_t overload_index,
                                          metadata_key key, metadata_value value) {
    method_set_record* method_set = data_.mutable_find_method_ptr(name);
    method_record* method =
        method_set != nullptr ? method_set->mutable_overload_at(overload_index) : nullptr;
    if (method == nullptr || !key) {
      return {registration_errc::invalid_field};
    }
    method->set_metadata(key, std::move(value));
    return {};
  }
  [[nodiscard]] error add_method_default_argument(string_name name, std::size_t overload_index,
                                                  any value) {
    method_set_record* method_set = data_.mutable_find_method_ptr(name);
    method_record* method =
        method_set != nullptr ? method_set->mutable_overload_at(overload_index) : nullptr;
    if (method == nullptr || !method->add_default_argument(std::move(value))) {
      return {registration_errc::invalid_field};
    }
    return {};
  }
  [[nodiscard]] error add_method_parameter_name(string_name method_name, std::size_t overload_index,
                                                string_name name) {
    method_set_record* method_set = data_.mutable_find_method_ptr(method_name);
    method_record* method =
        method_set != nullptr ? method_set->mutable_overload_at(overload_index) : nullptr;
    if (method == nullptr || !method->add_parameter_name(name)) {
      return {registration_errc::invalid_field};
    }
    return {};
  }
  [[nodiscard]] std::optional<method_position> add_method_overload(method_record method) {
    return data_.add_method_overload(std::move(method));
  }
  [[nodiscard]] method_record* mutable_method_at(method_position index) noexcept {
    auto* group = const_cast<method_set_record*>(data_.method_at(index.group));
    return group ? group->mutable_overload_at(index.overload) : nullptr;
  }

  [[nodiscard]] error add_nested_type(nested_type_data nested_type) {
    return data_.add_nested_type(std::move(nested_type));
  }

  [[nodiscard]] bool contains_capability(capability_key key) const noexcept {
    return data_.contains_capability(key);
  }
  [[nodiscard]] error add_capability(capability_key key, const void* capability) {
    return data_.add_capability(key, capability);
  }
  /** @brief 校验整份绑定并按协议标识保存，供各注册入口共用。 */
  template <typename C> [[nodiscard]] error add_binding(cap::capability_binding<C> binding) {
    if constexpr (requires { C::validate(binding); }) {
      if (!C::validate(binding))
        return registration_errc::invalid_argument;
    }
    return add_owned_capability(cap::contract_id<C>(),
                                make_owned_capability(std::move(binding), resource()));
  }
  [[nodiscard]] error add_owned_capability(capability_key key,
                                           memory::unique_ptr<owned_capability_base> capability) {
    return data_.add_owned_capability(key, std::move(capability));
  }

  [[nodiscard]] std::optional<std::size_t> add_construction(native_construction&& signature) {
    return data_.add_construction(std::move(signature));
  }
  [[nodiscard]] metadata_set& construction_metadata(std::size_t index) {
    return data_.construction_metadata(index);
  }

  [[nodiscard]] metadata_set& annotations() { return data_.annotations(); }

  [[nodiscard]] error set_type_metadata(metadata_key key, metadata_value value) {
    if (!key) {
      return {registration_errc::invalid_type};
    }
    data_.set_metadata(key, std::move(value));
    return {};
  }

  /** @brief 校验不依赖 registry 状态的记录结构。 */
  [[nodiscard]] error validate() const noexcept;

  [[nodiscard]] const type_record& data() const noexcept { return data_; }
  [[nodiscard]] type_record release() && noexcept { return std::move(data_); }

private:
  type_record data_{};
};

} // namespace caors::meta::detail

#endif
