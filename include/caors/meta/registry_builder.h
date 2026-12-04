// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_REGISTRY_BUILDER_H_
#define CAORS_META_REGISTRY_BUILDER_H_

#include "caors/base/result.h"
#include "caors/core/owned_object.h"
#include "caors/meta/annotated_construction.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/detail/method_model.h"
#include "caors/meta/detail/pending_type_record.h"
#include "caors/meta/detail/property_model.h"
#include "caors/meta/method_registration.h"
#include "caors/meta/property_constraints.h"
#include "caors/meta/registration/enumeration.h"
#include "caors/meta/registration/extension_builder.h"
#include "caors/meta/registration/proxy.h"
#include "caors/meta/registry_ref.h"

namespace caors::meta {

/** @brief 单线程构建独立的一代类型信息，成功冻结后可跨线程只读共享。 */
class registry_builder final {
public:
  registry_builder() = default;
  /** @brief 自定义资源须覆盖本代注册表和所有待提交候选的寿命。 */
  explicit registry_builder(registry_options options)
      : registry_(std::make_shared<registry>(options)) {}
  registry_builder(registry_builder&&) noexcept = default;
  registry_builder& operator=(registry_builder&&) noexcept = default;
  registry_builder(const registry_builder&) = delete;
  registry_builder& operator=(const registry_builder&) = delete;

  /** @brief 单个类型的待提交描述。注册失败保留第一个错误。 */
  template <typename T> class type_registration final {
  public:
    type_registration(type_registration&&) = default;
    type_registration& operator=(type_registration&&) = default;
    type_registration(const type_registration&) = delete;
    type_registration& operator=(const type_registration&) = delete;

    using property_proxy =
        detail::registration_proxy<type_registration, detail::proxy_target::property>;
    using method_proxy = detail::registration_proxy<type_registration, detail::proxy_target::method,
                                                    detail::method_position>;
    using construction_proxy =
        detail::registration_proxy<type_registration, detail::proxy_target::construction>;
    using enum_value_proxy =
        detail::registration_proxy<type_registration, detail::proxy_target::enum_value>;

    /** @brief 绑定成员或 getter/setter，返回借用类型候选的属性代理。用 property<nullptr, Setter>
     * 登记只写属性。 */
    template <auto Member, auto Setter = nullptr> property_proxy property(std::string_view name) {
      if (!can_edit())
        return {*this, 0};
      const auto index = pending_.property_count();
      const string_name key{name};
      if (key.empty() || pending_.find_property_ptr(key)) {
        status_ =
            key.empty() ? registration_errc::invalid_field : registration_errc::duplicate_field;
        return {*this, index};
      }

      detail::property_record property;
      if constexpr (std::is_member_object_pointer_v<decltype(Member)>) {
        static_assert(std::is_same_v<decltype(Setter), std::nullptr_t>);
        using P = std::remove_reference_t<decltype(std::declval<T&>().*Member)>;
        using model = detail::member_property_model<T, P, Member>;
        property = detail::property_record{
            key, detail::make_property_wrapper_with_resource<model>(pending_.resource(), model{}),
            pending_.resource()};
      } else {
        using getter = decltype(Member);
        if constexpr (std::is_same_v<getter, std::nullptr_t>) {
          static_assert(
              std::same_as<typename detail::member_setter_traits<decltype(Setter)>::class_type, T>);
        } else {
          static_assert(
              std::same_as<typename detail::const_member_getter_traits<getter>::class_type, T>);
        }
        using model = detail::accessor_property_model<T, getter, decltype(Setter)>;
        property = detail::property_record{key,
                                           detail::make_property_wrapper_with_resource<model>(
                                               pending_.resource(), model{Member, Setter}),
                                           pending_.resource()};
      }
      pending_.add_property(std::move(property));
      return {*this, index};
    }

    /** @brief 声明属性并在同一次调用中添加注解，等价于在属性代理上调用 operator()。 */
    template <auto Member, auto Setter = nullptr, typename M, typename... More>
    type_registration& property(std::string_view name, M&& annotation, More&&... rest) {
      return property<Member, Setter>(name)(std::forward<M>(annotation),
                                            std::forward<More>(rest)...);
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
      auto record = detail::make_method_record<T>(name, Method, pending_.resource());
      const auto position = pending_.add_method_overload(std::move(record));
      if (!position) {
        status_ = registration_errc::duplicate_method;
        return {*this, {}};
      }
      return {*this, *position};
    }

    /** @brief 按登记顺序添加枚举项。同值别名可分别附加类型化元数据。 */
    enum_value_proxy value(std::string_view name, T item)
      requires(std::is_enum_v<T> && cap::enumeration_traits<T>::enabled)
    {
      const auto index = enumerators_.binding.data.entries.size();
      if (can_edit())
        status_ = enumerators_.add(string_name{name}, item);
      return {*this, index};
    }

    /** @brief 登记一个可公开、无歧义转换的直接基类，用于成员查找和宿主地址调整。 */
    template <typename Base>
      requires(std::derived_from<T, Base> && !std::same_as<T, Base>)
    type_registration& base() {
      if (can_edit()) {
        if (pending_.parent_id())
          status_ = registration_errc::duplicate_component;
        else {
          const auto cast = detail::parent_cast_ops_for<T, Base>();
          pending_.set_parent_id(cast.parent);
          pending_.set_parent_cast(cast);
        }
      }
      return *this;
    }

    /** @brief 授权此类型作为独占 Base 句柄的可创建候选，无需先登记反射父类。 */
    template <typename Base>
      requires core::detail::owned_object_constructible<Base, T>
    type_registration& polymorphic_as() {
      if (!can_edit())
        return *this;
      using host = core::owned_object<Base>;
      const auto key = cap::capability_key_of<cap::detail::owned_candidate_key<host>>();
      if (candidates_.find(key)) {
        status_ = registration_errc::duplicate_component;
      } else {
        candidates_.entries.push_back({key, [](void* owner) {
                                         *static_cast<host*>(owner) =
                                             core::make_owned_as<Base, T>();
                                       }});
      }
      return *this;
    }
    /** @brief 为本代安装完整协议绑定，覆盖固有绑定。重复登记同一协议返回错误。 */
    template <typename C> type_registration& capability(cap::capability_binding<C> binding) {
      if (can_edit())
        status_ = pending_.add_binding(std::move(binding));
      return *this;
    }
    /** @brief 使用协议对 T 的默认适配或指定 Traits 构造完整绑定。 */
    template <typename C, typename Traits = typename C::template traits_type<T>>
    type_registration& capability() {
      if (!can_edit())
        return *this;
      return capability<C>(cap::capability_model<C, Traits>::make());
    }
    /** @brief 类型拥有该类型化扩展值，多个模块可独立挂载各自定义的元信息。 */
    template <typename M> type_registration& metadata(M value) {
      return emplace_metadata<M>(std::move(value));
    }

    /** @brief 直接构造类型注解，支持不可移动的载荷。重复类型导致本次提交失败。 */
    template <typename M, typename... Args> type_registration& emplace_metadata(Args&&... args) {
      if (can_edit())
        status_ = pending_.annotations().template emplace<M>(std::forward<Args>(args)...);
      return *this;
    }

    /** @brief 登记精确构造签名，返回借用该声明的注解代理。 */
    template <typename... A> construction_proxy constructor() {
      if (!can_edit())
        return {*this, 0};
      return add_construction(native_construction::make<T, A...>(*pending_.resource()));
    }
    template <typename... A, typename M> type_registration& constructor(M&& annotation) {
      return constructor<A...>()(std::forward<M>(annotation));
    }

    /** @brief 登记返回 T 或 result<T,E> 的工厂，注解仅作用于选中的函数。 */
    template <auto Factory> construction_proxy factory() {
      if (!can_edit())
        return {*this, 0};
      return add_construction(
          native_construction::make_factory<T, Factory>(*pending_.resource(), Factory));
    }
    template <auto Factory, typename M> type_registration& factory(M&& annotation) {
      return factory<Factory>()(std::forward<M>(annotation));
    }

    /** @brief 一次性提交完整类型及其属性。 */
    [[nodiscard]] error commit() {
      if (status_)
        return status_;
      auto target = writable_registry();
      if (!target)
        return registration_errc::invalid_argument;
      if (pending_.parent_id() && !target->contains(pending_.parent_id()))
        return registration_errc::missing_parent;
      if constexpr (std::is_enum_v<T> && cap::enumeration_traits<T>::enabled) {
        if (!enumerators_.binding.data.entries.empty()) {
          capability<cap::enumeration>(std::move(enumerators_.binding));
          if (status_)
            return status_;
        }
      }
      registry_.reset();
      if (!candidates_.entries.empty()) {
        using declarations = cap::detail::owned_candidate_declarations;
        status_ = pending_.add_owned_capability(cap::capability_key_of<declarations>(),
                                                cap::detail::make_owned_capability<declarations>(
                                                    std::move(candidates_), pending_.resource()));
        if (status_)
          return status_;
      }
      status_ = target->commit_type(std::move(pending_), typeid(T));
      return status_;
    }

  private:
    friend class registry_builder;
    template <typename, detail::proxy_target, typename> friend class detail::registration_proxy;

    construction_proxy add_construction(native_construction signature) {
      const auto index = pending_.add_construction(std::move(signature));
      if (!index) {
        status_ = registration_errc::duplicate_component;
        return {*this, 0};
      }
      return {*this, *index};
    }

    [[nodiscard]] std::shared_ptr<registry> writable_registry() const {
      auto target = registry_.lock();
      return target && !target->frozen() ? target : nullptr;
    }

    bool can_edit() {
      if (!status_ && !writable_registry())
        status_ = registration_errc::invalid_argument;
      return !status_;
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
      if constexpr (Target == detail::proxy_target::method) {
        auto& method = *pending_.mutable_method_at(index);
        if constexpr (parameter_name)
          return method.add_parameter_name(entry.name) ? error{}
                                                       : error{registration_errc::invalid_field};
        else if constexpr (default_argument)
          return method.add_default_argument(std::forward<M>(entry).value)
                     ? error{}
                     : error{registration_errc::invalid_field};
        else
          return method.mutable_metadata().template emplace<M>(std::forward<M>(entry));
      } else if constexpr (Target == detail::proxy_target::property) {
        auto& metadata = pending_.mutable_property_at(index)->mutable_metadata();
        if constexpr (std::same_as<entry_type, registration::property_range>)
          return detail::store_property_constraint(metadata, std::forward<M>(entry), false);
        else
          return metadata.template emplace<M>(std::forward<M>(entry));
      } else if constexpr (Target == detail::proxy_target::construction) {
        return pending_.construction_metadata(index).template emplace<M>(std::forward<M>(entry));
      } else {
        return enumerators_.annotate(index, std::forward<M>(entry));
      }
    }

    type_registration(const std::shared_ptr<registry>& target, base::guid guid,
                      std::string_view name)
        : registry_(target), pending_(type_id_of<T>(), string_name{name},
                                      target ? target->internal_resource() : nullptr),
          candidates_(pending_.resource()) {
      if (!target) {
        status_ = registration_errc::invalid_argument;
        return;
      }
      pending_.set_guid(guid);
      status_ = pending_.set_static_data(detail::static_type_record_ptr_of<T>());
    }
    std::weak_ptr<registry> registry_;
    detail::pending_type_record pending_;
    cap::detail::owned_candidate_declarations candidates_;
#if defined(_MSC_VER)
    [[msvc::no_unique_address]]
#else
    [[no_unique_address]]
#endif
    std::conditional_t<std::is_enum_v<T> && cap::enumeration_traits<T>::enabled,
                       detail::enumeration_registration<T>, cap::empty_data> enumerators_;
    error status_;
  };

  /** @brief 获取或创建本代模块。同名登记合并，冻结后禁止继续写入。 */
  [[nodiscard]] CAORS_API module_builder module(std::string_view name);

  /** @brief 在本代登记原生类型。注册器借用构建器，提交后方可发布。 */
  template <typename T> [[nodiscard]] type_registration<T> type(base::guid guid) {
    const auto name = detail::static_type_record_ptr_of<T>()->name();
    return type<T>(guid, name ? name.view() : detail::canonical_cpp_type_name<T>());
  }

  /** @brief 使用显式名称登记原生类型。 */
  template <typename T>
  [[nodiscard]] type_registration<T> type(base::guid guid, std::string_view name) {
    return type_registration<T>{registry_, guid, name};
  }
  /** @brief 追加一个独立扩展；可先于正式声明提交，也可只登记原生类型的能力或注解。 */
  template <typename T> [[nodiscard]] auto extend() {
    using U = std::remove_cvref_t<T>;
    if (registry_ && !extensions_)
      extensions_ = std::make_shared<detail::extension_queue>();
    const auto& native = *detail::static_type_record_ptr_of<U>();
    const auto name =
        native.name() ? native.name() : string_name{detail::canonical_cpp_type_name<U>()};
    return extension_builder<U>{extensions_, native, name,
                                registry_ ? *registry_->internal_resource()
                                          : memory::process_resource()};
  }
  /** @brief 解析所有扩展并冻结本代。失败返回冲突位置，保留已提交的声明和扩展以供重试。 */
  [[nodiscard]] CAORS_API result<registry_ref, build_diagnostic> build();

private:
  std::shared_ptr<registry> registry_ = std::make_shared<registry>();
  std::shared_ptr<detail::extension_queue> extensions_;
};

} // namespace caors::meta

#endif
