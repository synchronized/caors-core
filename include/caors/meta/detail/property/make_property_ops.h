// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/property/conversion.h"
#include "caors/meta/detail/property_data.h"
#include "caors/meta/detail/property/accessor_traits.h"
#include "caors/meta/value/detail/any_construction.h"

#include <functional>

namespace caors::meta::detail {

template <auto Member, auto Setter> struct static_accessors {
  static constexpr auto get = Member;
  static constexpr auto set = Setter;
};

template <typename Getter, typename Setter> struct stored_accessors {
  Getter get;
  Setter set;
};

template <typename Accessors> decltype(auto) accessors_at(const void* state) {
  if constexpr (std::is_empty_v<Accessors>)
    return Accessors{};
  else
    return *static_cast<const Accessors*>(state);
}

template <typename Setter, typename Owner, typename Value>
result<void> call_setter(Setter setter, Owner& host, Value&& value) {
  using R = std::invoke_result_t<Setter, Owner&, Value>;
  if constexpr (std::same_as<R, void>) {
    std::invoke(setter, host, std::forward<Value>(value));
    return {};
  } else {
    static_assert(std::same_as<R, bool>);
    if (std::invoke(setter, host, std::forward<Value>(value)))
      return {};
    return unexpected{error{registration_errc::invalid_field}};
  }
}

// GCC 12 需要从具体的访问器类型取出 setter，再传入调用模板。
template <typename Accessors> auto property_setter(const void* state) noexcept {
  if constexpr (std::is_empty_v<Accessors>)
    return Accessors::set;
  else
    return static_cast<const Accessors*>(state)->set;
}

/** @brief 静态成员与运行时成员共享语义；仅成员指针的取得方式不同。 */
template <typename Owner, typename Accessors> constexpr property_ops make_property_ops() {
  using G = std::remove_cv_t<decltype(Accessors::get)>;
  using S = std::remove_cv_t<decltype(Accessors::set)>;
  property_ops ops{};
  ops.owner = &resolve_native_type<Owner>;
  if constexpr (std::is_member_object_pointer_v<G>) {
    static_assert(std::same_as<S, std::nullptr_t>);
    using P = std::remove_reference_t<decltype(std::declval<Owner&>().*std::declval<G>())>;
    ops.value = &resolve_native_type<std::remove_cv_t<P>>;
    ops.convert = &convert_property<std::remove_cv_t<P>>;
    ops.borrow_const = [](const void* state, const void* host) -> const void* {
      return std::addressof(static_cast<const Owner*>(host)->*accessors_at<Accessors>(state).get);
    };
    if constexpr (!std::is_const_v<P>)
      ops.borrow_mutable = [](const void* state, void* host) -> void* {
        return std::addressof(static_cast<Owner*>(host)->*accessors_at<Accessors>(state).get);
      };
  } else {
    using traits = accessor_types<G, S>;
    using V = typename traits::value_type;
    ops.value = &resolve_native_type<V>;
    ops.convert = &convert_property<V>;
    if constexpr (!std::same_as<G, std::nullptr_t>) {
      static_assert(std::same_as<typename traits::class_type, Owner>);
      using R = typename traits::return_type;
      static_assert(!std::is_rvalue_reference_v<R>);
      if constexpr (std::is_lvalue_reference_v<R>) {
        ops.borrow_const = [](const void* state, const void* host) -> const void* {
          return std::addressof(
              std::invoke(accessors_at<Accessors>(state).get, *static_cast<const Owner*>(host)));
        };
        if constexpr (!std::is_const_v<std::remove_reference_t<R>>)
          ops.borrow_mutable = [](const void* state, void* host) -> void* {
            return std::addressof(
                std::invoke(accessors_at<Accessors>(state).get, *static_cast<Owner*>(host)));
          };
      } else {
        ops.read = [](const void* state, const void* host, type native,
                      caors::memory::memory_resource* resource) -> result<any> {
          auto value = any_construction::generate<V>(native, resource, [&]() -> V {
            return std::invoke(accessors_at<Accessors>(state).get,
                               *static_cast<const Owner*>(host));
          });
          if (!value)
            return unexpected{error{registration_errc::invalid_field}};
          return value;
        };
      }
    }
    if constexpr (!std::same_as<S, std::nullptr_t>) {
      using setter = member_setter_traits<S>;
      using modes = setter_modes<G, S>;
      static_assert(std::same_as<typename setter::class_type, Owner> &&
                    std::same_as<V, typename setter::value_type>);
      static_assert(modes::copy_setter || modes::move_setter);
      if constexpr (modes::copy_setter)
        ops.set_copy = [](const void* state, void* host, const void* source) {
          return call_setter(property_setter<Accessors>(state), *static_cast<Owner*>(host),
                             *static_cast<const V*>(source));
        };
      if constexpr (modes::move_setter)
        ops.set_move = [](const void* state, void* host, void* source) {
          return call_setter(property_setter<Accessors>(state), *static_cast<Owner*>(host),
                             std::move(*static_cast<V*>(source)));
        };
    }
  }
  return ops;
}

template <typename Owner, auto Member, auto Setter = nullptr> struct property_model {
  static property_data make(string_name name, caors::memory::memory_resource* resource) {
    static_assert(Member != nullptr || Setter != nullptr);
    static constexpr auto ops = make_property_ops<Owner, static_accessors<Member, Setter>>();
    constexpr bool mutable_member =
        std::is_member_object_pointer_v<decltype(Member)> && ops.borrow_mutable;
    return {name, ops, property_storage_kind::accessor, mutable_member, resource};
  }
};
} // namespace caors::meta::detail
