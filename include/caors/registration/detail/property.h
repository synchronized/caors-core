// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/property/model.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace caors::registration::detail {

template <typename T>
[[nodiscard]] bool property_type_matches_name(const meta::registry& context,
                                              std::string_view name) {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  const meta::type registered = context.find_type(type_id_of<type>());
  return registered && !registered.name().empty() && registered.name() == name;
}

template <typename Class, typename Property>
[[nodiscard]] std::size_t member_offset(Property Class::* member) noexcept {
  const auto* object = reinterpret_cast<const volatile Class*>(0x1000);
  const auto* property = &(object->*member);
  return reinterpret_cast<std::uintptr_t>(property) - reinterpret_cast<std::uintptr_t>(object);
}

template <typename Class, typename Property>
[[nodiscard]] meta::detail::property_record
make_property_record(const meta::registry& context, std::string_view name,
                     std::string_view type_name, Property Class::* member,
                     memory::memory_resource* resource = nullptr) {
  using property_type = std::remove_cv_t<Property>;
  if (!meta::detail::resolve_native_type<property_type>(nullptr) ||
      (!type_name.empty() && !property_type_matches_name<property_type>(context, type_name))) {
    return {};
  }

  using state = meta::detail::stored_accessors<Property Class::*, std::nullptr_t>;
  static constexpr auto ops = meta::detail::make_property_ops<Class, state>();
  return {string_name{name},
          ops,
          meta::detail::property_storage_kind::member,
          ops.borrow_mutable != nullptr,
          resource,
          state{member, nullptr},
          member_offset(member)};
}

template <typename Class, typename Getter>
[[nodiscard]] meta::detail::property_record
make_readonly_property_record(std::string_view name, Getter getter,
                              memory::memory_resource* resource = nullptr) {
  using getter_traits = meta::detail::const_member_getter_traits<Getter>;
  static_assert(std::is_same_v<typename getter_traits::class_type, Class>);
  using value_type = typename getter_traits::value_type;
  if (!meta::detail::resolve_native_type<value_type>(nullptr)) {
    return {};
  }

  using state = meta::detail::stored_accessors<Getter, std::nullptr_t>;
  static constexpr auto ops = meta::detail::make_property_ops<Class, state>();
  return {
      string_name{name},      ops, meta::detail::property_storage_kind::accessor, false, resource,
      state{getter, nullptr}, 0};
}

template <typename Class, typename Getter, typename Setter>
[[nodiscard]] meta::detail::property_record
make_accessor_property_record(std::string_view name, Getter getter, Setter setter,
                              memory::memory_resource* resource = nullptr) {
  using getter_traits = meta::detail::const_member_getter_traits<Getter>;
  using setter_traits = meta::detail::member_setter_traits<Setter>;
  static_assert(std::is_same_v<typename getter_traits::class_type, Class>);
  static_assert(std::is_same_v<typename setter_traits::class_type, Class>);
  static_assert(
      std::is_same_v<typename getter_traits::value_type, typename setter_traits::value_type>);
  using value_type = typename getter_traits::value_type;
  if (!meta::detail::resolve_native_type<value_type>(nullptr)) {
    return {};
  }

  using state = meta::detail::stored_accessors<Getter, Setter>;
  static constexpr auto ops = meta::detail::make_property_ops<Class, state>();
  return {
      string_name{name},     ops, meta::detail::property_storage_kind::accessor, false, resource,
      state{getter, setter}, 0};
}

} // namespace caors::registration::detail
