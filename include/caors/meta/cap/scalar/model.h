// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/model.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/cap/scalar/traits.h"
#include "caors/meta/error.h"

#include <new>
#include <utility>

namespace caors::meta::cap {
/** @brief 将标量适配提供的完整操作表冻结到同一绑定中。 */
template <typename Traits>
  requires Traits::enabled
struct capability_model<scalar, Traits> {
  static capability_binding<scalar> make() {
    if constexpr (requires { Traits::operations(); }) {
      return {Traits::operations(), {}};
    } else {
      using host = typename Traits::value_type;
      using value = typename Traits::canonical_type;
      static_assert(canonical_scalar<value>);
      scalar_ops ops{};
      ops.size = sizeof(value);
      ops.is_signed = std::is_arithmetic_v<value> && std::is_signed_v<value>;
      auto configure = [&](auto& reader, auto& writer) {
        if constexpr (requires(const host& h, value& out) { Traits::read(h, out); }) {
          reader = [](const void* p, value& out) noexcept {
            static_assert(noexcept(Traits::read(*static_cast<const host*>(p), out)));
            return Traits::read(*static_cast<const host*>(p), out);
          };
        }
        if constexpr (requires(host& h, value v) { Traits::write(h, v); })
          writer = [](void* p,
                      value v) noexcept(noexcept(Traits::write(*static_cast<host*>(p), v))) {
            return Traits::write(*static_cast<host*>(p), v);
          };
      };
      if constexpr (std::same_as<value, bool>) {
        ops.kind = scalar_kind::boolean;
        configure(ops.to_bool, ops.from_bool);
      } else if constexpr (std::same_as<value, std::int64_t>) {
        ops.kind = scalar_kind::signed_integer;
        configure(ops.to_i64, ops.from_i64);
        ops.accept_i64 = &accept<value>;
      } else if constexpr (std::same_as<value, std::uint64_t>) {
        ops.kind = scalar_kind::unsigned_integer;
        configure(ops.to_u64, ops.from_u64);
        ops.accept_u64 = &accept<value>;
      } else if constexpr (std::same_as<value, float>) {
        ops.kind = scalar_kind::floating_point;
        configure(ops.to_f32, ops.from_f32);
      } else if constexpr (std::same_as<value, double>) {
        ops.kind = scalar_kind::floating_point;
        configure(ops.to_f64, ops.from_f64);
      } else {
        ops.kind = scalar_kind::string;
        configure(ops.to_string, ops.from_string);
        if constexpr (requires { Traits::string_borrows_input; })
          ops.string_borrows_input = Traits::string_borrows_input;
      }
      scalar_data data{};
      if constexpr (requires(value v) { Traits::construct(v); }) {
        data.native_id = runtime_type_of<host>();
        data.construct = [](void* dest, scalar_value input) -> error {
          const auto* v = std::get_if<value>(&input);
          if (!v)
            return registration_errc::invalid_type;
          if constexpr (std::same_as<decltype(Traits::construct(*v)), host>) {
            ::new (dest) host(Traits::construct(*v));
          } else {
            auto result = Traits::construct(*v);
            if (!result)
              return result.error();
            if constexpr (std::is_move_constructible_v<host>)
              ::new (dest) host(std::move(*result));
            else
              ::new (dest) host(std::as_const(*result));
          }
          return {};
        };
      }
      return {ops, data};
    }
  }

private:
  template <typename V> static bool accept(V v) noexcept {
    if constexpr (requires { Traits::accept(v); }) {
      static_assert(noexcept(Traits::accept(v)));
      return Traits::accept(v);
    }
    return true;
  }
};
} // namespace caors::meta::cap
