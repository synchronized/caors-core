// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/type/native_ops_model.h"

namespace caors::meta::detail {

template <typename Getter> struct const_member_getter_traits;

template <typename Class, typename Return>
struct const_member_getter_traits<Return (Class::*)() const> {
  using class_type = Class;
  using return_type = Return;
  using value_type = std::remove_cv_t<std::remove_reference_t<Return>>;
};

template <typename Class, typename Return>
struct const_member_getter_traits<Return (Class::*)() const noexcept> {
  using class_type = Class;
  using return_type = Return;
  using value_type = std::remove_cv_t<std::remove_reference_t<Return>>;
};

// 外部类型的属性可通过以宿主为首参的函数接入，同样由 std::invoke 调用。
template <typename Class, typename Return>
struct const_member_getter_traits<Return (*)(const Class&)>
    : const_member_getter_traits<Return (Class::*)() const> {};

template <typename Class, typename Return>
struct const_member_getter_traits<Return (*)(const Class&) noexcept>
    : const_member_getter_traits<Return (*)(const Class&)> {};

template <typename Setter> struct member_setter_traits;

template <typename Class, typename Return, typename Parameter>
struct member_setter_traits<Return (Class::*)(Parameter)> {
  using class_type = Class;
  using return_type = Return;
  using parameter_type = Parameter;
  using value_type = std::remove_cv_t<std::remove_reference_t<Parameter>>;
};

template <typename Class, typename Return, typename Parameter>
struct member_setter_traits<Return (Class::*)(Parameter) noexcept> {
  using class_type = Class;
  using return_type = Return;
  using parameter_type = Parameter;
  using value_type = std::remove_cv_t<std::remove_reference_t<Parameter>>;
};

template <typename Class, typename Return, typename Parameter>
struct member_setter_traits<Return (*)(Class&, Parameter)>
    : member_setter_traits<Return (Class::*)(Parameter)> {};

template <typename Class, typename Return, typename Parameter>
struct member_setter_traits<Return (*)(Class&, Parameter) noexcept>
    : member_setter_traits<Return (*)(Class&, Parameter)> {};

template <typename Getter, typename Setter>
struct accessor_types : const_member_getter_traits<Getter> {};

template <typename Setter> struct accessor_types<std::nullptr_t, Setter> {
  using value_type = typename member_setter_traits<Setter>::value_type;
  using return_type = void;
};

// 只有字面量 nullptr 表示省略一侧。带类型的空指针不能生成调用操作。
template <typename Owner, auto Member, auto Setter> consteval bool valid_property_binding() {
  using G = decltype(Member);
  using S = decltype(Setter);
  if constexpr (std::is_member_object_pointer_v<G>) {
    return Member != nullptr && std::is_null_pointer_v<S>&&
             requires(Owner & object)
    {
      object.*Member;
    };
  } else if constexpr (std::is_null_pointer_v<G> && std::is_null_pointer_v<S>) {
    return false;
  } else {
    if constexpr (!std::is_null_pointer_v<G>) {
      if constexpr (!requires { typename const_member_getter_traits<G>::class_type; })
        return false;
      else if constexpr (Member == nullptr ||
                         !std::same_as<typename const_member_getter_traits<G>::class_type, Owner>)
        return false;
    }
    if constexpr (!std::is_null_pointer_v<S>) {
      if constexpr (!requires { typename member_setter_traits<S>::class_type; })
        return false;
      else if constexpr (Setter == nullptr ||
                         !std::same_as<typename member_setter_traits<S>::class_type, Owner>)
        return false;
    }
    if constexpr (requires {
                    typename const_member_getter_traits<G>::value_type;
                    typename member_setter_traits<S>::value_type;
                  })
      return std::same_as<typename const_member_getter_traits<G>::value_type,
                          typename member_setter_traits<S>::value_type>;
    return true;
  }
}

template <typename Getter, typename Setter> struct setter_modes {
  using value_type = typename accessor_types<Getter, Setter>::value_type;
  static constexpr bool copy_setter = [] {
    if constexpr (std::is_same_v<Setter, std::nullptr_t>)
      return false;
    else if constexpr (!std::is_invocable_v<Setter,
                                            typename member_setter_traits<Setter>::class_type&,
                                            const value_type&>)
      return false;
    else
      return std::is_reference_v<typename member_setter_traits<Setter>::parameter_type> ||
             meta_copy_constructible<value_type>::value;
  }();
  static constexpr bool move_setter = [] {
    if constexpr (std::is_same_v<Setter, std::nullptr_t>)
      return false;
    else
      return !std::is_lvalue_reference_v<typename member_setter_traits<Setter>::parameter_type> &&
             std::is_invocable_v<Setter, typename member_setter_traits<Setter>::class_type&,
                                 value_type&&>;
  }();
};

} // namespace caors::meta::detail
