// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/binding.h"
#include "caors/meta/detail/method_record.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/error.h"
#include "caors/meta/method_registration.h"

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
  [[nodiscard]] error set_static_data(const native_type_descriptor* fallback) noexcept {
    if (!fallback || fallback->id != data_.id()) {
      return {registration_errc::invalid_type};
    }

    if (fallback->conflicts_with_name(data_.name())) {
      return {registration_errc::inconsistent_type};
    }
    if (!data_.name()) {
      data_.set_name(fallback->name);
    }

    if (data_.guid() && fallback->guid && data_.guid() != fallback->guid) {
      return {registration_errc::inconsistent_type};
    }
    if (!data_.guid()) {
      data_.set_guid(fallback->guid);
    }

    data_.set_descriptor(*fallback);
    return {};
  }
  void set_parent_cast(parent_cast_ops cast) { data_.set_parent_cast(cast); }

  [[nodiscard]] std::size_t property_count() const noexcept { return data_.properties().size(); }
  [[nodiscard]] const property_record* property_at(std::size_t index) const noexcept {
    const auto fields = data_.properties();
    return index < fields.size() ? &fields[index] : nullptr;
  }
  [[nodiscard]] property_record* mutable_property_at(std::size_t index) noexcept {
    return const_cast<property_record*>(property_at(index));
  }
  [[nodiscard]] const property_record* find_property_ptr(string_name name) const noexcept {
    return data_.find_property_ptr(name);
  }
  /** @brief 返回待发布的本地属性元数据，继承属性由其声明类型持有。 */
  [[nodiscard]] metadata_set* property_annotations(string_name name) {
    auto* property = data_.mutable_find_property_ptr(name);
    return property ? &property->mutable_metadata() : nullptr;
  }
  [[nodiscard]] result<std::size_t> add_property(property_record property) {
    if (!property.valid())
      return unexpected{error{registration_errc::invalid_field}};
    if (find_property_ptr(property.name()))
      return unexpected{error{registration_errc::duplicate_field}};
    const auto index = property_count();
    data_.add_property(std::move(property));
    return index;
  }

  [[nodiscard]] std::optional<method_position> add_method_overload(method_record method) {
    return data_.add_method_overload(std::move(method));
  }
  [[nodiscard]] method_record* mutable_method_at(method_position index) noexcept {
    auto* group = index.group < data_.methods().size()
                      ? const_cast<method_set_record*>(&data_.methods()[index.group])
                      : nullptr;
    return group ? group->mutable_overload_at(index.overload) : nullptr;
  }

  template <typename M> error apply_method_entry(method_position position, M&& entry) {
    auto& method = *mutable_method_at(position);
    using entry_type = std::remove_cvref_t<M>;
    if constexpr (std::same_as<entry_type, registration::method_parameter_name_entry>)
      return method.add_parameter_name(entry.name) ? error{}
                                                   : error{registration_errc::invalid_field};
    else if constexpr (std::same_as<entry_type, registration::method_default_argument_entry>)
      return method.add_default_argument(std::forward<M>(entry).value)
                 ? error{} : error{registration_errc::invalid_field};
    else
      return method.mutable_metadata().template emplace<M>(std::forward<M>(entry));
  }

  [[nodiscard]] error add_nested_type(nested_type_data nested_type) {
    return data_.add_nested_type(std::move(nested_type));
  }

  /** @brief 校验整份绑定并按协议标识保存，供各注册入口共用。 */
  template <typename C> [[nodiscard]] error add_binding(cap::binding<C> binding) {
    if constexpr (requires { C::validate(binding); }) {
      if (!C::validate(binding))
        return registration_errc::invalid_argument;
    }
    return add_owned_capability(cap::contract_id<C>(),
                                cap::detail::make_owned_capability(std::move(binding), resource()));
  }
  [[nodiscard]] error
  add_owned_capability(type_id key,
                       memory::unique_ptr<cap::detail::owned_capability_base> capability) {
    return data_.add_owned_capability(key, std::move(capability));
  }

  [[nodiscard]] std::optional<std::size_t> add_construction(native_construction&& signature) {
    return data_.add_construction(std::move(signature));
  }
  [[nodiscard]] metadata_set& construction_metadata(std::size_t index) {
    return data_.construction_metadata(index);
  }

  [[nodiscard]] metadata_set& annotations() { return data_.annotations(); }

  /** @brief 校验不依赖 registry 状态的记录结构。 */
  [[nodiscard]] error validate() const noexcept;

  [[nodiscard]] const type_record& data() const noexcept { return data_; }
  [[nodiscard]] type_record release() && noexcept { return std::move(data_); }

private:
  type_record data_{};
};

} // namespace caors::meta::detail
