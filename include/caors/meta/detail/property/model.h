// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/constructor_access.h"
#include "caors/meta/detail/native_type_ops_model.h"
#include "caors/meta/detail/property_record.h"

#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename Class, typename Property, Property Class::* Member = nullptr>
struct member_property_model {
  std::size_t offset = 0;

  [[nodiscard]] const void* data(const void* object) const noexcept {
    if constexpr (Member != nullptr)
      return object ? std::addressof(static_cast<const Class*>(object)->*Member) : nullptr;
    else
      return object != nullptr ? static_cast<const unsigned char*>(object) + offset : nullptr;
  }

  [[nodiscard]] void* mutable_data(void* object) const noexcept {
    if constexpr (std::is_const_v<Property>) {
      return nullptr;
    } else if constexpr (Member != nullptr) {
      return object ? std::addressof(static_cast<Class*>(object)->*Member) : nullptr;
    } else {
      return object != nullptr ? static_cast<unsigned char*>(object) + offset : nullptr;
    }
  }

  static bool invoke(void* state, property_request_kind kind, request_payload payload) {
    using value_type = std::remove_cv_t<Property>;
    auto& model = *static_cast<member_property_model*>(state);

    switch (kind) {
    case property_request_kind::owner_type:
      payload.get<property_type_request>().result = resolve_native_type<Class>(nullptr);
      return true;
    case property_request_kind::value_type:
      payload.get<property_type_request>().result = resolve_native_type<value_type>(nullptr);
      return true;
    case property_request_kind::storage_info:
      payload.get<property_storage_info>() = property_storage_info{
          Member == nullptr ? property_storage_kind::member : property_storage_kind::accessor,
          model.offset,
          resolve_native_type<value_type>(payload.get<property_storage_info>().context),
          !std::is_const_v<Property>,
          true,
          !std::is_const_v<Property>,
          false,
      };
      return true;
    case property_request_kind::const_data: {
      auto& request = payload.get<property_const_data_request>();
      request.result = model.data(request.object);
      return true;
    }
    case property_request_kind::mutable_data: {
      auto& request = payload.get<property_mutable_data_request>();
      request.result = model.mutable_data(request.object);
      return true;
    }
    case property_request_kind::get_any: {
      auto& request = payload.get<property_get_any_request>();
      const auto* value = static_cast<const value_type*>(model.data(request.object));
      request.result = value != nullptr
                           ? any::copy_from_raw(request.value_type, value, request.resource)
                           : any{};
      return true;
    }
    case property_request_kind::set_any: {
      auto& request = payload.get<property_set_any_request>();
      request.result = request.copy_source_to<Property>(model.mutable_data(request.object));
      return true;
    }
    }

    return false;
  }
};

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

template <typename Setter> struct member_setter_traits;

template <typename Class, typename Return, typename Argument>
struct member_setter_traits<Return (Class::*)(Argument)> {
  using class_type = Class;
  using return_type = Return;
  using argument_type = Argument;
  using value_type = std::remove_cv_t<std::remove_reference_t<Argument>>;
};

template <typename Class, typename Return, typename Argument>
struct member_setter_traits<Return (Class::*)(Argument) noexcept> {
  using class_type = Class;
  using return_type = Return;
  using argument_type = Argument;
  using value_type = std::remove_cv_t<std::remove_reference_t<Argument>>;
};

template <typename Getter, typename Setter>
struct accessor_types : const_member_getter_traits<Getter> {};

template <typename Setter> struct accessor_types<std::nullptr_t, Setter> {
  using value_type = typename member_setter_traits<Setter>::value_type;
  using return_type = void;
};

template <typename Class, typename Getter, typename Setter = std::nullptr_t>
struct accessor_property_model {
  using getter_traits = accessor_types<Getter, Setter>;
  using return_type = typename getter_traits::return_type;
  using value_type = typename getter_traits::value_type;

  static constexpr bool copy_setter = [] {
    if constexpr (!std::is_invocable_v<Setter, Class&, const value_type&>)
      return false;
    else
      return std::is_reference_v<typename member_setter_traits<Setter>::argument_type> ||
             meta_copy_constructible<value_type>::value;
  }();
  static constexpr bool move_setter = [] {
    if constexpr (std::is_same_v<Setter, std::nullptr_t>)
      return false;
    else
      return !std::is_lvalue_reference_v<typename member_setter_traits<Setter>::argument_type> &&
             std::is_invocable_v<Setter, Class&, value_type&&>;
  }();

  Getter getter;
  Setter setter;

  [[nodiscard]] decltype(auto) get(const void* object) const {
    return std::invoke(getter, *static_cast<const Class*>(object));
  }

  [[nodiscard]] static constexpr bool writable() noexcept {
    return !std::is_same_v<Setter, std::nullptr_t>;
  }

  static bool invoke(void* state, property_request_kind kind, request_payload payload) {
    auto& model = *static_cast<accessor_property_model*>(state);

    switch (kind) {
    case property_request_kind::owner_type:
      payload.get<property_type_request>().result = resolve_native_type<Class>(nullptr);
      return true;
    case property_request_kind::value_type:
      payload.get<property_type_request>().result = resolve_native_type<value_type>(nullptr);
      return true;
    case property_request_kind::storage_info:
      payload.get<property_storage_info>() = property_storage_info{
          property_storage_kind::accessor,
          0,
          resolve_native_type<value_type>(payload.get<property_storage_info>().context),
          writable(),
          std::is_lvalue_reference_v<return_type>,
          false,
          writable(),
          nullptr,
          copy_setter,
          move_setter,
          !std::is_same_v<Getter, std::nullptr_t>,
      };
      return true;
    case property_request_kind::const_data: {
      auto& request = payload.get<property_const_data_request>();
      if constexpr (std::is_lvalue_reference_v<return_type>) {
        request.result =
            request.object != nullptr ? std::addressof(model.get(request.object)) : nullptr;
      } else {
        request.result = nullptr;
      }
      return true;
    }
    case property_request_kind::mutable_data: {
      auto& request = payload.get<property_mutable_data_request>();
      if constexpr (std::is_lvalue_reference_v<return_type> &&
                    !std::is_const_v<std::remove_reference_t<return_type>>) {
        request.result =
            request.object != nullptr ? std::addressof(model.get(request.object)) : nullptr;
      } else {
        request.result = nullptr;
      }
      return true;
    }
    case property_request_kind::get_any: {
      auto& request = payload.get<property_get_any_request>();
      if constexpr (std::is_same_v<Getter, std::nullptr_t>)
        return false;
      else {
        if (!request.object)
          return true;
        const auto& type = request.value_type;
        if constexpr (!std::is_reference_v<return_type>) {
          request.result = constructor_access::generate<value_type>(
              type, request.resource, [&]() -> value_type { return model.get(request.object); });
        } else {
          request.result =
              any::copy_from_raw(type, std::addressof(model.get(request.object)), request.resource);
        }
        return true;
      }
    }
    case property_request_kind::set_any: {
      auto& request = payload.get<property_set_any_request>();
      request.result = false;
      if constexpr (!std::is_same_v<Setter, std::nullptr_t>) {
        using setter_traits = member_setter_traits<Setter>;
        using setter_return = typename setter_traits::return_type;
        using argument_type = typename setter_traits::argument_type;
        static_assert(copy_setter || move_setter);
        static_assert(!std::is_lvalue_reference_v<argument_type> ||
                      std::is_const_v<std::remove_reference_t<argument_type>>);
        static_assert(std::is_void_v<setter_return> || std::is_same_v<setter_return, bool>);

        if (!request.object)
          return true;
        auto apply = [&](auto&& value) {
          auto& object = *static_cast<Class*>(request.object);
          if constexpr (std::is_void_v<setter_return>) {
            std::invoke(model.setter, object, std::forward<decltype(value)>(value));
            return true;
          } else {
            return std::invoke(model.setter, object, std::forward<decltype(value)>(value));
          }
        };
        if constexpr (move_setter) {
          if (request.exact_move) {
            request.result = apply(std::move(*static_cast<value_type*>(request.exact_move)));
            return true;
          }
        }
        if constexpr (copy_setter) {
          const auto* value = request.source ? request.source->template try_get<value_type>()
                                             : static_cast<const value_type*>(request.exact_copy);
          if (value)
            request.result = apply(*value);
        }
      }
      return true;
    }
    }

    return false;
  }
};

} // namespace caors::meta::detail
