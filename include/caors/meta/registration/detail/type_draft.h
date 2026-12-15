// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/core/owned_object.h"
#include "caors/identity/compiler_type_name.h"
#include "caors/identity/string_name.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/detail/construction/model.h"
#include "caors/meta/detail/method/model.h"
#include "caors/meta/detail/property/make_property_ops.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type/descriptor_model.h"
#include "caors/meta/property.h"
#include "caors/meta/registration/detail/binding.h"
#include "caors/meta/registration/detail/method_entry.h"
#include "caors/meta/registration/detail/property.h"
#include "caors/meta/registration/detail/proxy.h"
#include "caors/meta/registration/enumeration.h"
#include "caors/meta/registration/extension_builder.h"
#include "caors/meta/registry_ref.h"

#include <type_traits>

namespace caors::meta::registration::detail {
template <typename Member> struct member_object_pointer_traits;

template <typename Class, typename Property>
struct member_object_pointer_traits<Property Class::*> {
  using class_type = Class;
  using property_type = Property;
};

} // namespace caors::meta::registration::detail

namespace caors::meta {
class registry_builder;
namespace registration {
class declaration_batch;
}
}

namespace caors::meta::detail {
/** @brief 单个类型的待提交描述。注册失败保留第一个错误。 */
template <typename T> class type_draft final {
public:
  type_draft(type_draft&&) = default;
  // 成员代理按草稿地址和下标借用，不能原地换成另一份声明。
  type_draft& operator=(type_draft&&) = delete;
  type_draft(const type_draft&) = delete;
  type_draft& operator=(const type_draft&) = delete;

  using property_proxy = detail::registration_proxy<type_draft, detail::proxy_target::property>;
  using method_proxy =
      detail::registration_proxy<type_draft, detail::proxy_target::method, detail::method_position>;
  using construction_proxy =
      detail::registration_proxy<type_draft, detail::proxy_target::construction>;
  using enum_value_proxy = detail::registration_proxy<type_draft, detail::proxy_target::enum_value>;

  /** @brief 登记数据成员。 */
  template <typename Member> type_draft& property(std::string_view name, Member member) {
    (void)add_property(name, member);
    return *this;
  }

  /** @brief 将注解绑定到本次声明的成员。 */
  template <typename Member, typename... Entries>
    requires(std::is_member_object_pointer_v<Member> && sizeof...(Entries) > 0 &&
             (!std::is_convertible_v<Entries, std::string_view> && ...))
  type_draft& property(std::string_view name, Member member, Entries&&... entries) {
    return add_property(name, member)(std::forward<Entries>(entries)...);
  }

  /** @brief 使用显式类型名登记数据成员。 */
  template <typename Member>
  type_draft& property(std::string_view name, Member member, std::string_view type_name) {
    (void)add_property(name, member, type_name);
    return *this;
  }

  /** @brief 将读取和写入成员函数绑定为同一属性。 */
  template <typename Getter, typename Setter>
  type_draft& property(std::string_view name, Getter getter, Setter setter)
    requires(std::is_member_function_pointer_v<Getter> && std::is_member_function_pointer_v<Setter>)
  {
    (void)declare_property(name, [&](string_name stored) {
      return registration::detail::make_accessor_property_record<T>(stored, getter, setter,
                                                                    pending_->resource());
    });
    return *this;
  }

  /** @brief 将读取成员函数绑定为只读属性。 */
  template <typename Getter> type_draft& property_readonly(std::string_view name, Getter getter) {
    (void)declare_property(name, [&](string_name stored) {
      return registration::detail::make_readonly_property_record<T>(stored, getter,
                                                                    pending_->resource());
    });
    return *this;
  }

  /** @brief 注册自定义 factory。 */
  type_draft& factory(meta::construction::resource_factory_fn construct,
                      meta::construction::resource_destroy_fn destroy) {
    if (!can_edit())
      return *this;
    if (!construct || !destroy || !std::is_nothrow_destructible_v<T>) {
      status_ = {meta::registration_errc::invalid_type};
    } else {
      (void)add_construction(meta::detail::construction_record::make_resource_factory<T>(
          *pending_->resource(), construct, destroy));
    }
    return *this;
  }

  /** @brief 运行时方法指针与模板绑定共用签名和注解校验。 */
  template <typename Member, typename... Entries>
    requires std::is_member_function_pointer_v<Member>
  type_draft& method(std::string_view name, Member member, Entries&&... entries) {
    if (!can_edit())
      return *this;
    auto stored = string_name::try_intern(name, status_);
    if (status_.failed())
      return *this;
    auto record = detail::make_method_record<T>(stored, member, pending_->resource());
    auto position = pending_->add_method_overload(std::move(record));
    if (!position) {
      status_ = position.error();
      return *this;
    }
    return method_proxy{*this, *position}(std::forward<Entries>(entries)...);
  }

  /** @brief 预检本地声明及当前候选表的唯一性，不提前解析跨类型依赖。 */
  [[nodiscard]] error validate() const {
    if (status_.failed())
      return status_;
    auto target = writable_registry();
    if (!target || (enumerators_ && !cap::enumeration::validate(*enumerators_)))
      return registration_errc::invalid_argument;
    return target->validate_type(*pending_);
  }
  [[nodiscard]] error status() const noexcept { return status_; }

  /** @brief 声明逻辑基类，仅提供身份关系。安全地址转换请使用 base<Base>()。 */
  type_draft& base(type_id id) {
    if (can_edit())
      status_ = pending_->add_base({id});
    return *this;
  }

  /** @brief 允许先提交嵌套关系，build 时检查目标是否存在。 */
  template <typename Nested> type_draft& nested(std::string_view name) {
    return nested(name, type_id_of<Nested>());
  }
  type_draft& nested(std::string_view name, type_id id) {
    if (!can_edit())
      return *this;
    if (!id || id == pending_->id || name.empty()) {
      status_ = registration_errc::invalid_type;
      return *this;
    }
    auto stored = string_name::try_intern(name, status_);
    if (status_.ok())
      status_ = pending_->add_nested_type({stored, id});
    return *this;
  }

  /** @brief 绑定成员或 getter/setter，返回借用类型候选的属性代理。用 property<nullptr, Setter>
   * 登记只写属性。外部类型可绑定以 const T& 读取、以 T& 写入的自由函数。 */
  template <auto Member, auto Setter = nullptr> property_proxy property(std::string_view name) {
    return declare_property(name, [&](string_name stored) {
      return detail::property_model<T, Member, Setter>::make(stored, pending_->resource());
    });
  }

  /** @brief 声明属性并在同一次调用中添加注解，等价于在属性代理上调用 operator()。 */
  template <auto Member, auto Setter = nullptr, typename M, typename... More>
  type_draft& property(std::string_view name, M&& annotation, More&&... rest) {
    return property<Member, Setter>(name)(std::forward<M>(annotation), std::forward<More>(rest)...);
  }

  /** @brief 绑定具体成员方法。重载用成员指针类型选择，代理只修改本次声明的重载。 */
  template <auto Method>
    requires(
        std::same_as<
            typename detail::callable_signature<std::remove_cv_t<decltype(Method)>>::class_type,
            T> &&
        Method != nullptr)
  method_proxy method(std::string_view name) {
    if (!can_edit())
      return {*this, {}};
    if (name.empty()) {
      status_ = registration_errc::invalid_field;
      return {*this, {}};
    }
    const auto stored = string_name::try_intern(name, status_);
    if (status_.failed())
      return {*this, {}};
    auto record = detail::make_method_record<T>(stored, Method, pending_->resource());
    const auto position = pending_->add_method_overload(std::move(record));
    if (!position) {
      status_ = position.error();
      return {*this, {}};
    }
    return {*this, *position};
  }

  /** @brief 按登记顺序添加枚举项。同值别名可分别附加类型化元数据。 */
  enum_value_proxy value(std::string_view name, T item)
    requires(std::is_enum_v<T> && cap::enumeration_traits<T>::enabled)
  {
    if (!can_edit())
      return {*this, 0};
    using registration = detail::enumeration_registration<T>;
    if (!enumerators_)
      enumerators_ = install_data(cap::contract_id<cap::enumeration>(), registration::make());
    if (!enumerators_)
      return {*this, 0};
    const auto index = enumerators_->data.entries.size();
    const auto stored = string_name::try_intern(name, status_);
    if (status_.failed())
      return {*this, 0};
    status_ = registration::add(*enumerators_, stored, item);
    return {*this, index};
  }

  /** @brief 登记一个可公开、无歧义转换的直接基类，用于成员查找和宿主地址调整。 */
  template <typename Base>
    requires(std::derived_from<T, Base> && !std::same_as<T, Base>)
  type_draft& base() {
    if (can_edit())
      status_ = pending_->add_base(detail::parent_cast_ops_for<T, Base>());
    return *this;
  }

  /** @brief 授权此类型作为独占 Base 句柄的可创建候选，无需先登记反射父类。 */
  template <typename Base>
    requires caors::detail::owned_object_constructible<Base, T>
  type_draft& polymorphic_as() {
    if (!can_edit())
      return *this;
    using host = caors::owned_object<Base>;
    const auto key = type_id_of<host>();
    using declarations = cap::detail::owned_candidate_declarations;
    if (!candidates_)
      candidates_ = install_data(type_id_of<declarations>(), declarations{pending_->resource()});
    if (!candidates_)
      return *this;
    if (candidates_->find(key)) {
      status_ = registration_errc::duplicate_component;
    } else {
      candidates_->entries.push_back(
          {key, [](void* owner) { *static_cast<host*>(owner) = caors::make_owned_as<Base, T>(); }});
    }
    return *this;
  }
  /** @brief 为本代安装完整协议绑定，覆盖固有绑定。重复登记同一协议返回错误。 */
  template <typename C> type_draft& capability(cap::binding<C> binding) {
    if (!can_edit())
      return *this;
    if (!registration::detail::valid_binding<C>(binding))
      status_ = registration_errc::invalid_argument;
    else
      install_data(cap::contract_id<C>(), std::move(binding));
    return *this;
  }
  /** @brief 使用协议对 T 的默认适配或指定 Traits 构造完整绑定。 */
  template <typename C, typename Traits = typename C::template traits_type<T>>
  type_draft& capability() {
    if (!can_edit())
      return *this;
    return capability<C>(cap::model<C, Traits>::make());
  }
  /** @brief 类型拥有该类型化扩展值，多个模块可独立挂载各自定义的元信息。 */
  template <typename M> type_draft& metadata(M value) {
    return emplace_metadata<M>(std::move(value));
  }

  /** @brief 直接构造类型注解，支持不可移动的载荷。重复类型导致本次提交失败。 */
  template <typename M, typename... Args> type_draft& emplace_metadata(Args&&... args) {
    if (can_edit())
      status_ =
          detail::emplace_type_metadata<T, M>(pending_->annotations(), std::forward<Args>(args)...);
    return *this;
  }

  /** @brief 登记精确构造签名，返回借用该声明的注解代理。 */
  template <typename... Parameters> construction_proxy constructor() {
    if (!can_edit())
      return {*this, 0};
    if constexpr (std::is_constructible_v<T, Parameters...> && std::is_nothrow_destructible_v<T> &&
                  ((!std::is_volatile_v<std::remove_reference_t<Parameters>> &&
                    !(std::is_rvalue_reference_v<Parameters> &&
                      std::is_const_v<std::remove_reference_t<Parameters>>)) &&
                   ...)) {
      return add_construction(
          detail::construction_record::make_constructor<T, Parameters...>(*pending_->resource()));
    } else {
      status_ = registration_errc::invalid_type;
      return {*this, 0};
    }
  }
  template <typename... Parameters, typename M> type_draft& constructor(M&& annotation) {
    return constructor<Parameters...>()(std::forward<M>(annotation));
  }

  /** @brief 登记返回 T 或 result<T,E> 的工厂，注解仅作用于选中的函数。 */
  template <auto Factory> construction_proxy factory() {
    if (!can_edit())
      return {*this, 0};
    return add_construction(
        detail::construction_record::make_factory<T, Factory>(*pending_->resource(), Factory));
  }
  template <auto Factory, typename M> type_draft& factory(M&& annotation) {
    return factory<Factory>()(std::forward<M>(annotation));
  }

  /** @brief 将本地声明提交到构建器。成功后消耗候选，分配失败可继续编辑并重试。基类依赖在 build()
   * 时检查。 */
  [[nodiscard]] error commit() {
    if (status_.failed())
      return status_;
    auto target = writable_registry();
    if (!target)
      return registration_errc::invalid_argument;
    if (enumerators_ && !cap::enumeration::validate(*enumerators_))
      return registration_errc::invalid_argument;
    const auto status = target->stage_type(pending_);
    if (status.ok()) {
      candidates_ = nullptr;
      enumerators_ = nullptr;
      registry_.reset();
    }
    return status;
  }

private:
  friend class caors::meta::registry_builder;
  friend class caors::meta::registration::declaration_batch;

  static type_draft named(const std::shared_ptr<registry>& target, stable_type_id id,
                          std::string_view name) {
    if (name.empty())
      return type_draft{target, id, unexpected{error{registration_errc::invalid_argument}}};
    return type_draft{target, id, string_name::try_intern(name)};
  }
  template <typename, detail::proxy_target, typename> friend class detail::registration_proxy;

  // 静态和运行期成员指针共用插入与注解路径，代理只记录本次插入的下标。
  template <typename Make> property_proxy declare_property(std::string_view name, Make&& make) {
    if (!can_edit())
      return {*this, 0};
    const auto stored = string_name::try_intern(name, status_);
    if (status_.failed())
      return {*this, 0};
    auto index = pending_->add_property(make(stored));
    if (!index) {
      status_ = index.error();
      return {*this, 0};
    }
    return {*this, *index};
  }

  template <typename Member>
  property_proxy add_property(std::string_view name, Member member,
                              std::string_view type_name = {}) {
    using traits = registration::detail::member_object_pointer_traits<Member>;
    static_assert(std::is_same_v<typename traits::class_type, T>,
                  "Property member pointer owner must match builder type");
    return declare_property(name, [&](string_name stored) {
      return registration::detail::make_property_record(*writable_registry(), stored, type_name,
                                                        member, pending_->resource());
    });
  }

  template <typename Data> Data* install_data(type_id key, Data data) {
    auto owned = cap::detail::make_owned_capability(std::move(data), pending_->resource());
    auto* value = &owned->value();
    status_ = pending_->add_owned_capability(key, std::move(owned));
    return status_.failed() ? nullptr : value;
  }

  construction_proxy add_construction(detail::construction_record signature) {
    const auto index = pending_->add_construction(std::move(signature));
    if (!index) {
      status_ = index.error();
      return {*this, 0};
    }
    return {*this, *index};
  }

  [[nodiscard]] std::shared_ptr<registry> writable_registry() const {
    auto target = registry_.lock();
    return pending_ && target && !target->frozen() ? target : nullptr;
  }

  bool can_edit() {
    if (status_.ok() && !writable_registry())
      status_ = registration_errc::invalid_argument;
    return status_.ok();
  }

  template <detail::proxy_target Target, typename Index, typename M>
  error apply_entry(Index index, M&& entry) {
    using entry_type = std::remove_cvref_t<M>;
    constexpr bool parameter_name =
        std::is_same_v<entry_type, registration::method_parameter_name_entry>;
    constexpr bool default_argument =
        std::is_same_v<entry_type, registration::method_default_argument_entry>;
    static_assert(Target == detail::proxy_target::method || !(parameter_name || default_argument),
                  "Method options require a method declaration");
    if constexpr (std::same_as<entry_type, allow_mutable_borrow>) {
      static_assert(Target == detail::proxy_target::property);
      return pending_->property_at(index).enable_mutable_borrow()
                 ? error{}
                 : error{registration_errc::invalid_field};
    } else if constexpr (Target == detail::proxy_target::method) {
      return registration::detail::apply_method_entry(pending_->method_at(index),
                                                      std::forward<M>(entry));
    } else if constexpr (Target == detail::proxy_target::property) {
      auto& metadata = pending_->property_at(index).mutable_metadata();
      return metadata.template emplace<M>(std::forward<M>(entry));
    } else if constexpr (Target == detail::proxy_target::construction) {
      return pending_->construction_metadata(index).template emplace<M>(std::forward<M>(entry));
    } else {
      return detail::enumeration_registration<T>::annotate(*enumerators_, index,
                                                           std::forward<M>(entry));
    }
  }

  type_draft(const std::shared_ptr<registry>& target, stable_type_id stable_id,
             result<string_name> name)
      : status_(name ? error{} : name.error()), registry_(target) {
    if (status_.failed())
      return;
    if (!target || target->frozen() || !*name) {
      status_ = registration_errc::invalid_argument;
      return;
    }
    pending_ = make_type_record(type_id_of<T>(), *name, target->internal_resource());
    pending_->stable_id = stable_id;
    status_ = pending_->set_static_data(detail::type_descriptor_of<T>());
  }
  error status_;
  std::weak_ptr<registry> registry_;
  detail::type_record_ptr pending_;
  // 数据由 pending_ 拥有，候选可跨多次编辑和提交尝试使用同一份声明。
  cap::detail::owned_candidate_declarations* candidates_ = nullptr;
  cap::binding<cap::enumeration>* enumerators_ = nullptr;
};

} // namespace caors::meta::detail
