// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_REGISTRATION_TYPE_BUILDER_H_
#define CAORS_REGISTRATION_TYPE_BUILDER_H_

#include "caors/core/type_identity.h"
#include "caors/meta/annotated_construction.h"
#include "caors/meta/detail/method_model.h"
#include "caors/meta/detail/parent_cast_ops.h"
#include "caors/meta/detail/pending_type_record.h"
#include "caors/meta/detail/property_model.h"
#include "caors/meta/detail/static_type_record_model.h"
#include "caors/meta/error.h"
#include "caors/meta/metadata.h"
#include "caors/meta/method_registration.h"
#include "caors/meta/property.h"
#include "caors/meta/proxy.h"
#include "caors/meta/query.h"
#include "caors/meta/registration.h"
#include "caors/meta/registry.h"
#include "caors/serialization/error.h"
#include "caors/serialization/schema_query.h"
#include "caors/serialization/schema_registration.h"

#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::registration {

template <typename T> class type_builder;
template <typename T> class meta_section;
template <typename T> class serialization_section;

namespace detail {

template <typename Member> struct member_object_pointer_traits;

template <typename Class, typename Property>
struct member_object_pointer_traits<Property Class::*> {
  using class_type = Class;
  using property_type = Property;
};

template <typename Member> struct member_function_pointer_traits;

template <typename Class, typename Return, typename... Arguments>
struct member_function_pointer_traits<Return (Class::*)(Arguments...)> {
  using class_type = Class;
  using return_type = Return;
  static constexpr bool is_const = false;
};

template <typename Class, typename Return, typename... Arguments>
struct member_function_pointer_traits<Return (Class::*)(Arguments...) const> {
  using class_type = Class;
  using return_type = Return;
  static constexpr bool is_const = true;
};

template <typename Class, typename Return, typename... Arguments>
struct member_function_pointer_traits<Return (Class::*)(Arguments...) noexcept> {
  using class_type = Class;
  using return_type = Return;
  static constexpr bool is_const = false;
};

template <typename Class, typename Return, typename... Arguments>
struct member_function_pointer_traits<Return (Class::*)(Arguments...) const noexcept> {
  using class_type = Class;
  using return_type = Return;
  static constexpr bool is_const = true;
};

template <typename Entry>
inline constexpr bool is_property_entry_v =
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::metadata_entry> ||
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::property_schema_entry>;

template <typename Entry>
inline constexpr bool is_method_entry_v =
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::metadata_entry> ||
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::method_default_argument_entry> ||
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::method_parameter_name_entry>;

template <typename Child, typename Parent>
[[nodiscard]] constexpr meta::detail::parent_cast_ops parent_cast_ops_for() noexcept {
  using child_type = std::remove_cv_t<std::remove_reference_t<Child>>;
  using parent_type = std::remove_cv_t<std::remove_reference_t<Parent>>;
  static_assert(std::is_base_of_v<parent_type, child_type>, "Parent must be a base class of Child");

  return meta::detail::parent_cast_ops{
      runtime_type_of<parent_type>(),
      [](const void* value) noexcept -> const void* {
        return value != nullptr
                   ? static_cast<const parent_type*>(static_cast<const child_type*>(value))
                   : nullptr;
      },
      [](void* value) noexcept -> void* {
        return value != nullptr ? static_cast<parent_type*>(static_cast<child_type*>(value))
                                : nullptr;
      },
  };
}

} // namespace detail

/**
 * @brief 跨模块类型注册构建器。
 *
 * builder 在注册阶段持有独立的 `pending_type_record`，meta 属性/方法、serialization schema 和
 * 显式能力都写入 pending 记录；`commit()` 校验成功后一次性发布为 registry 内的
 * `type_record`。
 */
template <typename T> class type_builder {
public:
  using value_type = std::remove_cv_t<std::remove_reference_t<T>>;

  type_builder(meta::context& ctx, std::string_view name)
      : registry_(&ctx.get_registry()),
        pending_(runtime_type_of<value_type>(), base::string_name::intern(name),
                 registry_->state_resource_) {
    if (name.empty()) {
      status_ = {meta::registration_errc::invalid_argument};
    }
  }

  /** @brief 设置类型稳定 GUID。 */
  type_builder& guid(type_guid guid_value) {
    pending_.set_guid(guid_value);
    return *this;
  }

  /** @brief 设置类型稳定 GUID。 */
  type_builder& guid(caors::guid guid_value) { return guid(type_guid{guid_value}); }

  /** @brief 设置已注册父类型 id。 */
  type_builder& parent(type_id parent_id) {
    pending_.set_parent_id(parent_id);
    return *this;
  }

  /** @brief 设置 C++ 父类型并保存安全 upcast 信息。 */
  template <typename Parent> type_builder& parent() {
    pending_.set_parent_id(runtime_type_of<Parent>());
    pending_.set_parent_cast(detail::parent_cast_ops_for<value_type, Parent>());
    return *this;
  }

  /** @brief 进入 meta 属性、方法和基础能力注册段。 */
  [[nodiscard]] meta_section<T> meta() noexcept { return meta_section<T>{*this}; }

  /** @brief 进入序列化 schema 注册段。 */
  [[nodiscard]] serialization_section<T> serialization() noexcept {
    serialization_enabled_ = true;
    return serialization_section<T>{*this};
  }

  /** @brief 提交 pending 类型数据；已注册类型不会被继续修改。 */
  [[nodiscard]] error commit() {
    status_ = prepare_for_commit();
    if (status_) {
      return status_;
    }

    memory::memory_resource* registration_resource = pending_.resource();
    status_ = registry_->commit_type(std::move(pending_), typeid(value_type));
    if (!status_) {
      committed_type_ = registry_->template find_type<value_type>();
      if (serialization_enabled_) {
        status_ = serialization::prepare_type_schema(committed_type_, serialization_schema_);
        if (status_) {
          return status_;
        }

        status_ = meta::detail::register_owned_capability(
            *registry_, committed_type_.id(),
            meta::capability_key_of<serialization::schema_capability>(),
            meta::detail::make_owned_capability<serialization::type_schema>(serialization_schema_,
                                                                            registration_resource));
      }
    }
    return status_;
  }

  /** @brief 校验 pending 类型数据和 registry 冲突，不发布类型记录。 */
  [[nodiscard]] error validate() {
    status_ = prepare_for_commit();
    if (status_) {
      return status_;
    }

    status_ = registry_->validate_type(pending_, typeid(value_type));
    return status_;
  }

  [[nodiscard]] meta::type get() const noexcept {
    return committed_type_ ? committed_type_
                           : (registry_ != nullptr ? registry_->template find_type<value_type>()
                                                   : meta::type{});
  }

  [[nodiscard]] error result() const noexcept { return status_; }
  [[nodiscard]] bool succeeded() const noexcept { return !status_; }

private:
  friend class meta_section<T>;
  friend class serialization_section<T>;

  /** @brief 注册默认 factory。 */
  type_builder& register_factory() {
    return register_factory(meta::detail::resource_default_construct_fn_of<value_type>(),
                            meta::detail::resource_destroy_fn_of<value_type>());
  }

  [[nodiscard]] error prepare_for_commit() {
    if (status_) {
      return status_;
    }

    const meta::detail::type_record* fallback =
        meta::detail::static_type_record_ptr_of<value_type>();
    if (fallback == nullptr || !fallback->valid() || !fallback->value_ops().valid()) {
      return {meta::registration_errc::invalid_type};
    }

    error result = pending_.set_static_data(fallback);
    if (result) {
      return result;
    }

    return validate_serialization_schema();
  }

  [[nodiscard]] error validate_serialization_schema() const {
    if (!serialization_enabled_) {
      return {};
    }

    if (!serialization_schema_.valid()) {
      return {serialization::errc::invalid_field};
    }

    if (serialization_schema_.fields.empty()) {
      return {};
    }

    const meta::type parent_type = pending_.parent_id() && registry_ != nullptr
                                       ? registry_->find_type(pending_.parent_id())
                                       : meta::type{};
    for (const serialization::field_schema& field : serialization_schema_.fields) {
      const bool local_property = pending_.find_property_ptr(field.field_name) != nullptr;
      const bool inherited_property =
          parent_type && static_cast<bool>(parent_type.find_property(
                             field.field_name, meta::member_search::include_bases));
      if (!local_property && !inherited_property) {
        return {serialization::errc::not_found};
      }
    }

    return {};
  }

  /** @brief 注册自定义 factory。 */
  type_builder& register_factory(meta::value_ops::resource_construct_fn construct,
                                 meta::resource_destroy_fn destroy) {
    if (!construct || !destroy) {
      status_ = {meta::registration_errc::invalid_type};
    } else if (!pending_.add_construction(
                   meta::native_construction::make_resource_factory<value_type>(
                       *pending_.resource(), construct, destroy))) {
      status_ = {meta::registration_errc::duplicate_component};
    }
    return *this;
  }

  /** @brief 登记可由运行期参数调用的原生构造签名。 */
  template <typename... Arguments> type_builder& register_constructor() {
    if constexpr (std::is_constructible_v<value_type, Arguments...> &&
                  std::is_nothrow_destructible_v<value_type> &&
                  ((!std::is_volatile_v<std::remove_reference_t<Arguments>> &&
                    !(std::is_rvalue_reference_v<Arguments> &&
                      std::is_const_v<std::remove_reference_t<Arguments>>)) &&
                   ...)) {
      if (!pending_.add_construction(
              meta::native_construction::make_constructor<value_type, Arguments...>(
                  *pending_.resource())))
        status_ = {meta::registration_errc::duplicate_component};
    } else {
      status_ = {meta::registration_errc::invalid_type};
    }
    return *this;
  }

  /** @brief 写入类型 metadata。 */
  template <typename Value> type_builder& register_metadata(std::string_view key, Value&& value) {
    return register_metadata(base::string_name::intern(key), std::forward<Value>(value));
  }

  /** @brief 写入类型 metadata。 */
  template <typename Value> type_builder& register_metadata(base::string_name key, Value&& value) {
    if (!key) {
      status_ = {meta::registration_errc::invalid_type};
      return *this;
    }

    status_ =
        pending_.set_type_metadata(key, meta::make_metadata_value(std::forward<Value>(value)));
    return *this;
  }

  /** @brief 挂载外部生命周期管理的运行期 capability。 */
  template <typename Capability> type_builder& register_capability(const Capability* capability) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    status_ = pending_.add_capability(meta::capability_key_of<capability_type>(), capability);
    return *this;
  }

  /** @brief 挂载由 CAORS 持有的运行期 capability。 */
  template <typename Capability>
    requires(!std::is_pointer_v<std::remove_reference_t<Capability>>)
  type_builder& register_capability(Capability&& capability) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    status_ = pending_.add_owned_capability(
        meta::capability_key_of<capability_type>(),
        meta::detail::make_owned_capability<capability_type>(
            capability_type{std::forward<Capability>(capability)}, pending_.resource()));
    return *this;
  }

  /** @brief 按 capability 约定同时挂载 ops 函数表和动态数据。 */
  template <typename Capability, typename Ops, typename Data>
  type_builder& register_capability(Ops&& ops, Data&& data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if constexpr (meta::detail::has_capability_ops_type_v<capability_type> &&
                  meta::detail::has_capability_data_type_v<capability_type>) {
      using ops_type = typename meta::detail::capability_ops_type<capability_type>::type;
      using data_type = typename meta::detail::capability_data_type<capability_type>::type;

      status_ =
          pending_.add_owned_capability(meta::capability_key_of<ops_type>(),
                                        meta::detail::make_owned_capability<ops_type>(
                                            ops_type{std::forward<Ops>(ops)}, pending_.resource()));
      if (!status_) {
        status_ = pending_.add_owned_capability(
            meta::capability_key_of<capability_type>(),
            meta::detail::make_owned_capability<data_type>(data_type{std::forward<Data>(data)},
                                                           pending_.resource()));
      }
    } else {
      (void)ops;
      (void)data;
      status_ = {meta::registration_errc::unsupported};
    }
    return *this;
  }

  /** @brief 按 capability key 挂载外部生命周期管理的动态数据。 */
  template <typename Capability>
  type_builder& register_capability_data(
      const typename meta::detail::capability_data_type<Capability>::type* data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if constexpr (meta::detail::has_capability_data_type_v<capability_type>) {
      status_ = pending_.add_capability(meta::capability_key_of<capability_type>(), data);
    } else {
      (void)data;
      status_ = {meta::registration_errc::unsupported};
    }
    return *this;
  }

  /** @brief 按 capability key 挂载由 CAORS 持有的动态数据。 */
  template <typename Capability, typename Data>
  type_builder& register_capability_data(Data&& data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if constexpr (meta::detail::has_capability_data_type_v<capability_type>) {
      using data_type = typename meta::detail::capability_data_type<capability_type>::type;
      status_ = pending_.add_owned_capability(
          meta::capability_key_of<capability_type>(),
          meta::detail::make_owned_capability<data_type>(data_type{std::forward<Data>(data)},
                                                         pending_.resource()));
    } else {
      (void)data;
      status_ = {meta::registration_errc::unsupported};
    }
    return *this;
  }

  /** @brief 从 C++ 类型静态 capability provider 挂载 capability。 */
  template <typename Capability> type_builder& register_capability() {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if constexpr (meta::detail::has_capability_model_v<capability_type, value_type>) {
      using model_type = meta::capability_model<capability_type, value_type>;
      using ops_type = typename model_type::ops_type;
      const ops_type* ops = model_type::get();
      status_ = ops != nullptr ? pending_.add_capability(meta::capability_key_of<ops_type>(), ops)
                               : error{meta::registration_errc::unsupported};
    } else if constexpr (meta::detail::has_capability_auto_model_v<capability_type, value_type>) {
      using model_type = typename capability_type::template model<value_type>;
      using ops_type = typename model_type::ops_type;
      const ops_type* ops = model_type::get();
      status_ = ops != nullptr ? pending_.add_capability(meta::capability_key_of<ops_type>(), ops)
                               : error{meta::registration_errc::unsupported};
    } else {
      const capability_type* capability = meta::capabilities::get<capability_type, value_type>();
      status_ =
          capability != nullptr
              ? pending_.add_capability(meta::capability_key_of<capability_type>(), capability)
              : error{meta::registration_errc::unsupported};
    }
    return *this;
  }

  template <typename Member>
  [[nodiscard]] base::string_name add_property(std::string_view name, Member member,
                                               std::string_view type_name = {}) {
    if (status_) {
      return {};
    }

    static_assert(std::is_member_object_pointer_v<Member>,
                  "registration::type_builder::property requires a data member pointer");
    using traits_type = detail::member_object_pointer_traits<Member>;
    using owner_type = typename traits_type::class_type;
    using property_type = std::remove_cv_t<typename traits_type::property_type>;
    static_assert(std::is_same_v<owner_type, value_type>,
                  "Property member pointer owner must match builder type");

    if (type_name.empty() && !caors::meta::resolve<property_type>()) {
      status_ = {meta::registration_errc::invalid_field};
      return {};
    }

    meta::detail::property_record property =
        meta::detail::make_property_record<value_type, typename traits_type::property_type>(
            name, type_name, meta::detail::member_offset(member), pending_.resource());
    if (!property.valid() || pending_.find_property_ptr(property.name()) != nullptr) {
      status_ = {property.valid() ? meta::registration_errc::duplicate_field
                                  : meta::registration_errc::invalid_field};
      return {};
    }

    const base::string_name property_name = property.name();
    pending_.add_property(std::move(property));
    status_ = {};
    return property_name;
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     const meta::registration::metadata_entry& entry) {
    return set_property_entry(property_name, entry.key, entry.value);
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     meta::registration::metadata_entry&& entry) {
    return set_property_entry(property_name, entry.key, std::move(entry.value));
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     const meta::registration::property_schema_entry& entry) {
    return set_property_schema_entry(property_name, entry);
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     meta::registration::property_schema_entry&& entry) {
    return set_property_schema_entry(property_name, std::move(entry));
  }

  type_builder& set_property_entry(base::string_name property_name, meta::metadata_key key,
                                   meta::metadata_value value) {
    if (!key || !property_name) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.set_property_metadata(property_name, key, std::move(value));
    return *this;
  }

  type_builder& set_property_schema_entry(base::string_name property_name,
                                          meta::registration::property_schema_entry entry) {
    if (!property_name) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.apply_property_schema_entry(property_name, std::move(entry));
    return *this;
  }

  template <typename Getter, typename Setter>
  [[nodiscard]] base::string_name add_property(std::string_view name, Getter getter,
                                               Setter setter) {
    if (status_) {
      return {};
    }

    static_assert(std::is_member_function_pointer_v<Getter>,
                  "registration::type_builder::property getter must be a member function pointer");
    static_assert(std::is_member_function_pointer_v<Setter>,
                  "registration::type_builder::property setter must be a member function pointer");

    meta::detail::property_record property =
        meta::detail::make_accessor_property_record<value_type>(name, getter, setter,
                                                                pending_.resource());
    if (!property.valid() || pending_.find_property_ptr(property.name()) != nullptr) {
      status_ = {property.valid() ? meta::registration_errc::duplicate_field
                                  : meta::registration_errc::invalid_field};
      return {};
    }

    const base::string_name property_name = property.name();
    pending_.add_property(std::move(property));
    status_ = {};
    return property_name;
  }

  template <typename Getter>
  [[nodiscard]] base::string_name add_readonly_property(std::string_view name, Getter getter) {
    if (status_) {
      return {};
    }

    static_assert(
        std::is_member_function_pointer_v<Getter>,
        "registration::type_builder::property_readonly requires a member function pointer");

    meta::detail::property_record property =
        meta::detail::make_readonly_property_record<value_type>(name, getter, pending_.resource());
    if (!property.valid() || pending_.find_property_ptr(property.name()) != nullptr) {
      status_ = {property.valid() ? meta::registration_errc::duplicate_field
                                  : meta::registration_errc::invalid_field};
      return {};
    }

    const base::string_name property_name = property.name();
    pending_.add_property(std::move(property));
    status_ = {};
    return property_name;
  }

  template <typename Member>
  [[nodiscard]] std::pair<base::string_name, std::size_t> add_method(std::string_view name,
                                                                     Member member) {
    if (status_) {
      return {};
    }

    static_assert(std::is_member_function_pointer_v<Member>,
                  "registration::type_builder::method requires a member function pointer");
    using traits_type = detail::member_function_pointer_traits<Member>;
    using owner_type = typename traits_type::class_type;
    static_assert(std::is_same_v<owner_type, value_type>,
                  "Method member pointer owner must match builder type");

    meta::detail::method_record method =
        meta::detail::make_method_record<value_type>(name, member, pending_.resource());
    if (!method.valid()) {
      status_ = {meta::registration_errc::invalid_field};
      return {};
    }

    const base::string_name method_name = method.name();
    const auto position = pending_.add_method_overload(std::move(method));
    if (!position) {
      status_ = {meta::registration_errc::duplicate_method};
      return {};
    }

    status_ = {};
    return {method_name, position->overload};
  }

  type_builder& add_nested(std::string_view name, meta::type nested_type) {
    if (status_) {
      return *this;
    }

    if (name.empty() || !nested_type.registered() || nested_type.id() == pending_.id()) {
      status_ = {meta::registration_errc::invalid_type};
      return *this;
    }

    status_ = pending_.add_nested_type(
        meta::detail::nested_type_data{base::string_name::intern(name), nested_type.id()});
    return *this;
  }

  template <typename Nested> type_builder& add_nested(std::string_view name) {
    using nested_type = std::remove_cv_t<std::remove_reference_t<Nested>>;
    meta::type nested =
        registry_ != nullptr ? registry_->template find_type<nested_type>() : meta::type{};
    if (!nested.registered()) {
      status_ = {meta::registration_errc::missing_type};
      return *this;
    }

    return add_nested(name, nested);
  }

  type_builder& apply_method_entry(base::string_name method_name, std::size_t overload_index,
                                   const meta::registration::metadata_entry& entry) {
    return set_method_metadata(method_name, overload_index, entry.key, entry.value);
  }

  type_builder& apply_method_entry(base::string_name method_name, std::size_t overload_index,
                                   meta::registration::metadata_entry&& entry) {
    return set_method_metadata(method_name, overload_index, entry.key, std::move(entry.value));
  }

  type_builder& apply_method_entry(base::string_name method_name, std::size_t overload_index,
                                   const meta::registration::method_default_argument_entry& entry) {
    return add_method_default_argument(method_name, overload_index, entry.value);
  }

  type_builder& apply_method_entry(base::string_name method_name, std::size_t overload_index,
                                   meta::registration::method_default_argument_entry&& entry) {
    return add_method_default_argument(method_name, overload_index, std::move(entry.value));
  }

  type_builder& apply_method_entry(base::string_name method_name, std::size_t overload_index,
                                   meta::registration::method_parameter_name_entry entry) {
    return add_method_parameter_name(method_name, overload_index, entry.name);
  }

  type_builder& set_method_metadata(base::string_name method_name, std::size_t overload_index,
                                    meta::metadata_key key, meta::metadata_value value) {
    if (!key || !method_name || overload_index == static_cast<std::size_t>(-1)) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.set_method_metadata(method_name, overload_index, key, std::move(value));
    return *this;
  }

  type_builder& add_method_default_argument(base::string_name method_name,
                                            std::size_t overload_index, meta::any value) {
    if (!value || !method_name || overload_index == static_cast<std::size_t>(-1)) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.add_method_default_argument(method_name, overload_index, std::move(value));
    return *this;
  }

  type_builder& add_method_parameter_name(base::string_name method_name, std::size_t overload_index,
                                          base::string_name name) {
    if (!name || !method_name || overload_index == static_cast<std::size_t>(-1)) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.add_method_parameter_name(method_name, overload_index, name);
    return *this;
  }

  meta::registry* registry_ = nullptr;
  meta::detail::pending_type_record pending_{};
  meta::type committed_type_{};
  serialization::type_schema serialization_schema_{};
  bool serialization_enabled_ = false;
  error status_{};
};

/** @brief `registration::type_builder` 的 meta 注册段。 */
template <typename T> class meta_section {
public:
  explicit meta_section(type_builder<T>& owner) noexcept : owner_(&owner) {}

  meta_section& guid(type_guid guid_value) {
    owner_->guid(guid_value);
    return *this;
  }

  meta_section& guid(caors::guid guid_value) {
    owner_->guid(guid_value);
    return *this;
  }

  meta_section& parent(type_id parent_id) {
    owner_->parent(parent_id);
    return *this;
  }

  template <typename Parent> meta_section& parent() {
    owner_->template parent<Parent>();
    return *this;
  }

  meta_section& factory() {
    owner_->register_factory();
    return *this;
  }

  meta_section& factory(meta::value_ops::resource_construct_fn construct,
                        meta::resource_destroy_fn destroy) {
    owner_->register_factory(construct, destroy);
    return *this;
  }

  template <typename... Arguments> meta_section& constructor() {
    owner_->template register_constructor<Arguments...>();
    return *this;
  }

  template <typename Member> meta_section& property(std::string_view name, Member member) {
    (void)owner_->add_property(name, member);
    return *this;
  }

  template <typename Member, typename... Entries>
    requires(sizeof...(Entries) > 0 && (detail::is_property_entry_v<Entries> && ...))
  meta_section& property(std::string_view name, Member member, Entries&&... entries) {
    const base::string_name property_name = owner_->add_property(name, member);
    if (property_name) {
      (owner_->apply_property_entry(property_name, std::forward<Entries>(entries)), ...);
    }
    return *this;
  }

  template <typename Member>
  meta_section& property(std::string_view name, Member member, std::string_view type_name) {
    (void)owner_->add_property(name, member, type_name);
    return *this;
  }

  template <typename Getter, typename Setter>
  meta_section& property(std::string_view name, Getter getter, Setter setter)
    requires(!std::is_convertible_v<Setter, std::string_view> &&
             !detail::is_property_entry_v<Setter>)
  {
    (void)owner_->add_property(name, getter, setter);
    return *this;
  }

  template <typename Getter> meta_section& property_readonly(std::string_view name, Getter getter) {
    (void)owner_->add_readonly_property(name, getter);
    return *this;
  }

  template <typename Member> meta_section& method(std::string_view name, Member member) {
    (void)owner_->add_method(name, member);
    return *this;
  }

  template <typename Member, typename... Entries>
    requires(sizeof...(Entries) > 0 && (detail::is_method_entry_v<Entries> && ...))
  meta_section& method(std::string_view name, Member member, Entries&&... entries) {
    const auto [method_name, overload_index] = owner_->add_method(name, member);
    if (method_name) {
      (owner_->apply_method_entry(method_name, overload_index, std::forward<Entries>(entries)),
       ...);
    }
    return *this;
  }

  template <typename Nested> meta_section& nested(std::string_view name) {
    owner_->template add_nested<Nested>(name);
    return *this;
  }

  meta_section& nested(std::string_view name, meta::type nested_type) {
    owner_->add_nested(name, nested_type);
    return *this;
  }

  template <typename Capability> meta_section& capability(const Capability* capability) {
    owner_->register_capability(capability);
    return *this;
  }

  template <typename Capability>
    requires(!std::is_pointer_v<std::remove_reference_t<Capability>>)
  meta_section& capability(Capability&& capability) {
    owner_->register_capability(std::forward<Capability>(capability));
    return *this;
  }

  template <typename Capability> meta_section& capability() {
    owner_->template register_capability<Capability>();
    return *this;
  }

  template <typename Capability, typename Ops, typename Data>
  meta_section& capability(Ops&& ops, Data&& data) {
    owner_->template register_capability<Capability>(std::forward<Ops>(ops),
                                                     std::forward<Data>(data));
    return *this;
  }

  template <typename Capability>
  meta_section&
  capability_data(const typename meta::detail::capability_data_type<Capability>::type* data) {
    owner_->template register_capability_data<Capability>(data);
    return *this;
  }

  template <typename Capability, typename Data> meta_section& capability_data(Data&& data) {
    owner_->template register_capability_data<Capability>(std::forward<Data>(data));
    return *this;
  }

  template <typename Value> meta_section& metadata(std::string_view key, Value&& value) {
    owner_->register_metadata(key, std::forward<Value>(value));
    return *this;
  }

  [[nodiscard]] serialization_section<T> serialization() noexcept {
    return owner_->serialization();
  }

  [[nodiscard]] error commit() { return owner_->commit(); }
  [[nodiscard]] error validate() { return owner_->validate(); }

private:
  type_builder<T>* owner_ = nullptr;
};

/** @brief `registration::type_builder` 的序列化 schema 注册段。 */
template <typename T> class serialization_section {
public:
  explicit serialization_section(type_builder<T>& owner) noexcept : owner_(&owner) {}

  serialization_section& field(std::string_view field_name, std::string_view serialized_name = {},
                               bool skipped = false, std::uint32_t field_id = 0) {
    owner_->serialization_schema_.fields.emplace_back(
        serialization::make_field(field_name, serialized_name, skipped, field_id));
    return *this;
  }

  serialization_section& field(serialization::field_options options) {
    owner_->serialization_schema_.fields.emplace_back(std::move(options));
    return *this;
  }

  serialization_section& fields(std::initializer_list<serialization::field_options> fields) {
    for (const serialization::field_options& field : fields) {
      owner_->serialization_schema_.fields.emplace_back(field);
    }
    return *this;
  }

  [[nodiscard]] meta_section<T> meta() noexcept { return owner_->meta(); }

  [[nodiscard]] error commit() { return owner_->commit(); }
  [[nodiscard]] error validate() { return owner_->validate(); }

private:
  type_builder<T>* owner_ = nullptr;
};

/** @brief 创建跨模块类型注册构建器。 */
template <typename T>
[[nodiscard]] type_builder<T> type_(meta::context& ctx, std::string_view name) {
  return type_builder<T>{ctx, name};
}

/** @brief 使用默认上下文创建跨模块类型注册构建器。 */
template <typename T> [[nodiscard]] type_builder<T> type_(std::string_view name) {
  return type_<T>(meta::default_context(), name);
}

/** @brief 使用类型身份声明的名称创建构建器，空名称在校验时返回错误。 */
template <typename T> [[nodiscard]] type_builder<T> type_() {
  return type_<T>(core::declared_type_name<T>());
}

} // namespace caors::registration

#endif
