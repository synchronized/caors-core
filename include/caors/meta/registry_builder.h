// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/compiler_type_name.h"
#include "caors/base/result.h"
#include "caors/core/owned_object.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/detail/construction/model.h"
#include "caors/meta/detail/method/model.h"
#include "caors/meta/registration/detail/binding.h"
#include "caors/meta/detail/property/make_property_ops.h"
#include "caors/identity/string_name.h"
#include "caors/meta/registration/detail/method_entry.h"
#include "caors/meta/registration/enumeration.h"
#include "caors/meta/registration/extension_builder.h"
#include "caors/meta/registration/detail/proxy.h"
#include "caors/meta/registry_ref.h"

#include <type_traits>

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
     * 登记只写属性。外部类型可绑定以 const T& 读取、以 T& 写入的自由函数。 */
    template <auto Member, auto Setter = nullptr> property_proxy property(std::string_view name) {
      if (!can_edit())
        return {*this, 0};
      const auto stored = string_name::try_intern(name, status_);
      if (status_.failed())
        return {*this, 0};
      auto index = pending_.add_property(
          detail::property_model<T, Member, Setter>::make(stored, pending_.resource()));
      if (!index) {
        status_ = index.error();
        return {*this, 0};
      }
      return {*this, *index};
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
      const auto stored = string_name::try_intern(name, status_);
      if (status_.failed())
        return {*this, {}};
      auto record = detail::make_method_data<T>(stored, Method, pending_.resource());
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
    type_registration& base() {
      if (can_edit())
        status_ = pending_.add_base(detail::parent_cast_ops_for<T, Base>());
      return *this;
    }

    /** @brief 授权此类型作为独占 Base 句柄的可创建候选，无需先登记反射父类。 */
    template <typename Base>
      requires caors::detail::owned_object_constructible<Base, T>
    type_registration& polymorphic_as() {
      if (!can_edit())
        return *this;
      using host = caors::owned_object<Base>;
      const auto key = type_id_of<host>();
      using declarations = cap::detail::owned_candidate_declarations;
      if (!candidates_)
        candidates_ = install_data(type_id_of<declarations>(), declarations{pending_.resource()});
      if (!candidates_)
        return *this;
      if (candidates_->find(key)) {
        status_ = registration_errc::duplicate_component;
      } else {
        candidates_->entries.push_back({key, [](void* owner) {
                                         *static_cast<host*>(owner) =
                                             caors::make_owned_as<Base, T>();
                                       }});
      }
      return *this;
    }
    /** @brief 为本代安装完整协议绑定，覆盖固有绑定。重复登记同一协议返回错误。 */
    template <typename C> type_registration& capability(cap::binding<C> binding) {
      if (can_edit())
        status_ = registration::detail::add_binding(pending_, std::move(binding));
      return *this;
    }
    /** @brief 使用协议对 T 的默认适配或指定 Traits 构造完整绑定。 */
    template <typename C, typename Traits = typename C::template traits_type<T>>
    type_registration& capability() {
      if (!can_edit())
        return *this;
      return capability<C>(cap::model<C, Traits>::make());
    }
    /** @brief 类型拥有该类型化扩展值，多个模块可独立挂载各自定义的元信息。 */
    template <typename M> type_registration& metadata(M value) {
      return emplace_metadata<M>(std::move(value));
    }

    /** @brief 直接构造类型注解，支持不可移动的载荷。重复类型导致本次提交失败。 */
    template <typename M, typename... Args> type_registration& emplace_metadata(Args&&... args) {
      if (can_edit())
        status_ = detail::emplace_type_metadata<T, M>(pending_.annotations(),
                                                      std::forward<Args>(args)...);
      return *this;
    }

    /** @brief 登记精确构造签名，返回借用该声明的注解代理。 */
    template <typename... Parameters> construction_proxy constructor() {
      if (!can_edit())
        return {*this, 0};
      return add_construction(
          detail::construction_data::make<T, Parameters...>(*pending_.resource()));
    }
    template <typename... Parameters, typename M> type_registration& constructor(M&& annotation) {
      return constructor<Parameters...>()(std::forward<M>(annotation));
    }

    /** @brief 登记返回 T 或 result<T,E> 的工厂，注解仅作用于选中的函数。 */
    template <auto Factory> construction_proxy factory() {
      if (!can_edit())
        return {*this, 0};
      return add_construction(
          detail::construction_data::make_factory<T, Factory>(*pending_.resource(), Factory));
    }
    template <auto Factory, typename M> type_registration& factory(M&& annotation) {
      return factory<Factory>()(std::forward<M>(annotation));
    }

    /** @brief 将本地声明提交到构建器。成功后消耗候选，分配失败可继续编辑并重试。基类依赖在 build() 时检查。 */
    [[nodiscard]] error commit() {
      if (status_.failed())
        return status_;
      auto target = writable_registry();
      if (!target)
        return registration_errc::invalid_argument;
      if (enumerators_ && !cap::enumeration::validate(*enumerators_))
        return registration_errc::invalid_argument;
      const auto status = target->stage_type(pending_);
      if (status.ok())
        registry_.reset();
      return status;
    }

  private:
    friend class registry_builder;
    template <typename, detail::proxy_target, typename> friend class detail::registration_proxy;

    template <typename Data> Data* install_data(type_id key, Data data) {
      auto owned = cap::detail::make_owned_capability(std::move(data), pending_.resource());
      auto* value = &owned->value();
      status_ = pending_.add_owned_capability(key, std::move(owned));
      return status_.failed() ? nullptr : value;
    }

    construction_proxy add_construction(detail::construction_data signature) {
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
        return pending_.property_at(index).enable_mutable_borrow()
                   ? error{}
                   : error{registration_errc::invalid_field};
      } else if constexpr (Target == detail::proxy_target::method) {
        return registration::detail::apply_method_entry(pending_.method_at(index),
                                                        std::forward<M>(entry));
      } else if constexpr (Target == detail::proxy_target::property) {
        auto& metadata = pending_.property_at(index).mutable_metadata();
        return metadata.template emplace<M>(std::forward<M>(entry));
      } else if constexpr (Target == detail::proxy_target::construction) {
        return pending_.construction_metadata(index).template emplace<M>(std::forward<M>(entry));
      } else {
        return detail::enumeration_registration<T>::annotate(*enumerators_, index, std::forward<M>(entry));
      }
    }

    type_registration(const std::shared_ptr<registry>& target, caors::guid guid,
                      result<string_name> name)
        : status_(name ? error{} : name.error()), registry_(target),
          pending_(type_id_of<T>(), name.value_or(string_name{}),
                   target ? target->internal_resource() : nullptr) {
      if (status_.failed())
        return;
      if (!target) {
        status_ = registration_errc::invalid_argument;
        return;
      }
      pending_.guid = guid;
      status_ = pending_.set_static_data(detail::type_descriptor_of<T>());
    }
    error status_;
    std::weak_ptr<registry> registry_;
    detail::type_data pending_;
    // 数据由 pending_ 拥有，候选可跨多次编辑和提交尝试使用同一份声明。
    cap::detail::owned_candidate_declarations* candidates_ = nullptr;
    cap::binding<cap::enumeration>* enumerators_ = nullptr;
  };

  /** @brief 获取或创建本代模块。同名登记合并，冻结后禁止继续写入。 */
  [[nodiscard]] CAORS_API module_builder module(std::string_view name);

  /** @brief 用显式持久身份登记类型，复用既有 GUID 冲突检查。 */
  template <typename T> [[nodiscard]] type_registration<T> stable_type(stable_type_id id) {
    return type<T>(id.value());
  }
  /** @brief 显示名可随版本变化，持久身份由调用方明确给出。 */
  template <typename T>
  [[nodiscard]] type_registration<T> stable_type(stable_type_id id, std::string_view name) {
    return type<T>(id.value(), name);
  }

  /** @brief 在本代登记原生类型。注册器借用构建器，提交后方可发布。 */
  template <typename T> [[nodiscard]] type_registration<T> type(caors::guid guid) {
    using U = std::remove_cvref_t<T>;
    return type_registration<T>{registry_, guid, default_registration_name<U>()};
  }

  /** @brief 使用显式名称登记原生类型。 */
  template <typename T>
  [[nodiscard]] type_registration<T> type(caors::guid guid, std::string_view name) {
    return type_registration<T>{registry_, guid, string_name::try_intern(name)};
  }
  /** @brief 追加一个独立扩展；可先于正式声明提交，也可只登记原生类型的能力或注解。 */
  template <typename T> [[nodiscard]] auto extend() {
    using U = std::remove_cvref_t<T>;
    if (registry_ && !extensions_)
      extensions_ = std::make_shared<detail::extension_queue>();
    const auto& native = *detail::type_descriptor_of<U>();
    return extension_builder<U>{extensions_, native, default_registration_name<U>(),
                                registry_ ? *registry_->internal_resource()
                                          : caors::default_resource()};
  }
  /** @brief 解析所有扩展并冻结本代。失败返回冲突位置，保留已提交的声明和扩展以供重试。 */
  [[nodiscard]] CAORS_API result<registry_ref, build_diagnostic> build();

private:
  // 仅登记与扩展采用编译器拼写兜底，驻留失败直接传回调用方。
  template <typename T> static result<string_name> default_registration_name() {
    auto name = detail::resolve_native_name<T>({});
    if (name && !*name)
      return string_name::try_intern(caors::compiler_type_name<T>());
    return name;
  }

  std::shared_ptr<registry> registry_ = std::make_shared<registry>();
  std::shared_ptr<detail::extension_queue> extensions_;
};

} // namespace caors::meta
