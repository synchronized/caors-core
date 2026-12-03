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

#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::registration {

template <typename T> class type_builder;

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
    meta::detail::property_constraint_entry<Entry>;

template <typename Entry>
inline constexpr bool is_method_entry_v =
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::metadata_entry> ||
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::method_default_argument_entry> ||
    std::is_same_v<std::remove_cvref_t<Entry>, meta::registration::method_parameter_name_entry>;

} // namespace detail

/**
 * @brief 跨模块类型注册构建器。
 *
 * 属性、方法和类型化元数据先写入草稿，由 commit() 一次发布。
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
    pending_.set_parent_cast(meta::detail::parent_cast_ops_for<value_type, Parent>());
    return *this;
  }

  /** @brief 登记数据成员。 */
  template <typename Member> type_builder& property(std::string_view name, Member member) {
    (void)add_property(name, member);
    return *this;
  }

  /** @brief 将注解绑定到本次声明的成员。 */
  template <typename Member, typename... Entries>
    requires(std::is_member_object_pointer_v<Member> && sizeof...(Entries) > 0 &&
             (!std::is_convertible_v<Entries, std::string_view> && ...))
  type_builder& property(std::string_view name, Member member, Entries&&... entries) {
    const base::string_name property_name = add_property(name, member);
    if (property_name) {
      (apply_property_entry(property_name, std::forward<Entries>(entries)), ...);
    }
    return *this;
  }

  /** @brief 使用显式类型名登记数据成员。 */
  template <typename Member>
  type_builder& property(std::string_view name, Member member, std::string_view type_name) {
    (void)add_property(name, member, type_name);
    return *this;
  }

  /** @brief 将读取和写入成员函数绑定为同一属性。 */
  template <typename Getter, typename Setter>
  type_builder& property(std::string_view name, Getter getter, Setter setter)
    requires(std::is_member_function_pointer_v<Getter> && std::is_member_function_pointer_v<Setter>)
  {
    (void)add_property(name, getter, setter);
    return *this;
  }

  /** @brief 将读取成员函数绑定为只读属性。 */
  template <typename Getter> type_builder& property_readonly(std::string_view name, Getter getter) {
    (void)add_readonly_property(name, getter);
    return *this;
  }

  /** @brief 登记成员方法。 */
  template <typename Member> type_builder& method(std::string_view name, Member member) {
    (void)add_method(name, member);
    return *this;
  }

  /** @brief 将注解绑定到本次声明的成员。 */
  template <typename Member, typename... Entries>
    requires(sizeof...(Entries) > 0 && (detail::is_method_entry_v<Entries> && ...))
  type_builder& method(std::string_view name, Member member, Entries&&... entries) {
    const auto [method_name, overload_index] = add_method(name, member);
    if (method_name) {
      (apply_method_entry(method_name, overload_index, std::forward<Entries>(entries)), ...);
    }
    return *this;
  }

  /** @brief 按 C++ 类型登记具名嵌套关系。 */
  template <typename Nested> type_builder& nested(std::string_view name) {
    add_nested<Nested>(name);
    return *this;
  }

  /** @brief 登记指向已解析类型的嵌套关系。 */
  type_builder& nested(std::string_view name, meta::type nested_type) {
    add_nested(name, nested_type);
    return *this;
  }

  /** @brief 注册默认 factory。 */
  type_builder& factory() {
    return factory(meta::detail::resource_default_construct_fn_of<value_type>(),
                   meta::detail::resource_destroy_fn_of<value_type>());
  }

  /** @brief 注册自定义 factory。 */
  type_builder& factory(meta::value_ops::resource_construct_fn construct,
                        meta::resource_destroy_fn destroy) {
    if (status_)
      return *this;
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
  template <typename... Arguments> type_builder& constructor() {
    if (status_)
      return *this;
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
  template <typename Value> type_builder& metadata(std::string_view key, Value&& value) {
    if (!status_) {
      const auto name = base::string_name::intern(key);
      status_ = name ? pending_.set_type_metadata(
                           name, meta::make_metadata_value(std::forward<Value>(value)))
                     : error{meta::registration_errc::invalid_type};
    }
    return *this;
  }

  /** @brief 挂载外部生命周期管理的运行期 capability。 */
  template <typename Capability> type_builder& capability(const Capability* capability) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
    status_ = pending_.add_capability(meta::capability_key_of<capability_type>(), capability);
    return *this;
  }

  /** @brief 按协议标识发布完整绑定，供类型和宿主查询。 */
  template <typename C> type_builder& capability(meta::cap::capability_binding<C> binding) {
    if (!status_)
      status_ = pending_.add_binding(std::move(binding));
    return *this;
  }

  /** @brief 挂载由 CAORS 持有的运行期 capability。 */
  template <typename Capability>
    requires(!std::is_pointer_v<std::remove_reference_t<Capability>>)
  type_builder& capability(Capability&& capability) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
    status_ = pending_.add_owned_capability(
        meta::capability_key_of<capability_type>(),
        meta::detail::make_owned_capability<capability_type>(
            capability_type{std::forward<Capability>(capability)}, pending_.resource()));
    return *this;
  }

  /** @brief 按 capability 约定同时挂载 ops 函数表和动态数据。 */
  template <typename Capability, typename Ops, typename Data>
  type_builder& capability(Ops&& ops, Data&& data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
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
  type_builder&
  capability_data(const typename meta::detail::capability_data_type<Capability>::type* data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
    if constexpr (meta::detail::has_capability_data_type_v<capability_type>) {
      status_ = pending_.add_capability(meta::capability_key_of<capability_type>(), data);
    } else {
      (void)data;
      status_ = {meta::registration_errc::unsupported};
    }
    return *this;
  }

  /** @brief 按 capability key 挂载由 CAORS 持有的动态数据。 */
  template <typename Capability, typename Data> type_builder& capability_data(Data&& data) {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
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
  template <typename Capability> type_builder& capability() {
    using capability_type = std::remove_cv_t<std::remove_reference_t<Capability>>;
    if (status_)
      return *this;
    status_ = meta::detail::add_inferred_capability<capability_type, value_type>(pending_);
    return *this;
  }

  /** @brief 将类型化元数据保存在本类型的草稿中，同类注解重复登记时返回错误。 */
  template <typename M> type_builder& metadata(M value) {
    if (!status_)
      status_ = pending_.annotations().template emplace<M>(std::move(value));
    return *this;
  }

  /** @brief 提交 pending 类型数据；已注册类型不会被继续修改。 */
  [[nodiscard]] error commit() {
    status_ = prepare_for_commit();
    if (status_) {
      return status_;
    }

    status_ = registry_->commit_type(std::move(pending_), typeid(value_type));
    if (!status_)
      committed_type_ = registry_->template find_type<value_type>();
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
  [[nodiscard]] error prepare_for_commit() {
    if (status_) {
      return status_;
    }

    const meta::detail::type_record* fallback =
        meta::detail::static_type_record_ptr_of<value_type>();
    if (fallback == nullptr || !fallback->valid() || !fallback->value_ops().valid()) {
      return {meta::registration_errc::invalid_type};
    }

    return pending_.set_static_data(fallback);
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

  template <typename M>
    requires(!detail::is_property_entry_v<M>)
  type_builder& apply_property_entry(base::string_name property_name, M&& entry) {
    if (!status_)
      status_ = pending_.property_annotations(property_name)
                    ->template emplace<std::remove_cvref_t<M>>(std::forward<M>(entry));
    return *this;
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     const meta::registration::metadata_entry& entry) {
    return set_property_entry(property_name, entry.key, entry.value);
  }

  type_builder& apply_property_entry(base::string_name property_name,
                                     meta::registration::metadata_entry&& entry) {
    return set_property_entry(property_name, entry.key, std::move(entry.value));
  }

  template <meta::detail::property_constraint_entry C>
  type_builder& apply_property_entry(base::string_name property_name, C&& entry) {
    if (status_)
      return *this;
    status_ = pending_.set_property_constraint(property_name, std::forward<C>(entry));
    return *this;
  }

  type_builder& set_property_entry(base::string_name property_name, meta::metadata_key key,
                                   meta::metadata_value value) {
    if (status_)
      return *this;
    if (!key || !property_name) {
      status_ = {meta::registration_errc::invalid_field};
      return *this;
    }

    status_ = pending_.set_property_metadata(property_name, key, std::move(value));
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
  error status_{};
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
