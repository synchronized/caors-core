// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/string_name.h"
#include "caors/config.h"
#include "caors/containers/string.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/cap/scalar/traits.h"

#include <limits>
#include <string>
#include <type_traits>

namespace caors::meta::cap {
namespace detail {
template <typename T> using scalar_type = std::remove_cv_t<std::remove_reference_t<T>>;

template <typename T>
inline constexpr bool owning_scalar_string_v = std::is_same_v<scalar_type<T>, containers::string> ||
                                               std::is_same_v<scalar_type<T>, std::string>;

template <typename T>
inline constexpr bool scalar_string_v =
    owning_scalar_string_v<T> || std::is_same_v<scalar_type<T>, std::string_view> ||
    std::is_same_v<scalar_type<T>, identity::string_name>;

template <typename T>
concept scalar_integer = std::integral<T> && sizeof(T) <= sizeof(std::uint64_t);

template <typename T>
inline constexpr bool scalar_supported_v =
    scalar_integer<scalar_type<T>> || std::is_same_v<scalar_type<T>, float> ||
    std::is_same_v<scalar_type<T>, double> || scalar_string_v<T>;

template <typename T, typename = void> struct scalar_model {
  inline static const scalar_ops value{};
};

template <typename T>
struct scalar_model<T, std::enable_if_t<std::is_same_v<scalar_type<T>, bool>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_bool(const void* object, bool& result) noexcept {
    result = *static_cast<const type*>(object);
    return true;
  }

  [[nodiscard]] static bool from_bool(void* object, bool source) noexcept {
    *static_cast<type*>(object) = source;
    return true;
  }

  inline static const scalar_ops value{
      scalar_kind::boolean,
      sizeof(type),
      false,
      false,
      &to_bool,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &from_bool,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
  };
};

template <typename T>
struct scalar_model<T, std::enable_if_t<std::is_same_v<scalar_type<T>, char>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_string(const void* object, std::string_view& result) noexcept {
    result = std::string_view{static_cast<const char*>(object), 1};
    return true;
  }

  [[nodiscard]] static bool from_string(void* object, std::string_view source) noexcept {
    if (source.size() != 1) {
      return false;
    }

    *static_cast<type*>(object) = source[0];
    return true;
  }

  inline static const scalar_ops value{
      scalar_kind::character,
      sizeof(type),
      false,
      false,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &to_string,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &from_string,
  };
};

template <typename T>
struct scalar_model<
    T,
    std::enable_if_t<std::is_integral_v<scalar_type<T>> && !std::is_same_v<scalar_type<T>, bool> &&
                     !std::is_same_v<scalar_type<T>, char> && std::is_signed_v<scalar_type<T>>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_i64(const void* object, std::int64_t& result) noexcept {
    result = static_cast<std::int64_t>(*static_cast<const type*>(object));
    return true;
  }

  [[nodiscard]] static bool from_i64(void* object, std::int64_t source) noexcept {
    if (source < static_cast<std::int64_t>(std::numeric_limits<type>::min()) ||
        source > static_cast<std::int64_t>(std::numeric_limits<type>::max())) {
      return false;
    }

    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  [[nodiscard]] static bool from_u64(void* object, std::uint64_t source) noexcept {
    if (source > static_cast<std::uint64_t>(std::numeric_limits<type>::max())) {
      return false;
    }

    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  inline static const scalar_ops value{
      scalar_kind::signed_integer,
      sizeof(type),
      true,
      false,
      nullptr,
      &to_i64,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &from_i64,
      &from_u64,
      nullptr,
      nullptr,
      [](std::int64_t n) noexcept {
        return n >= std::numeric_limits<type>::min() && n <= std::numeric_limits<type>::max();
      },
      nullptr,
  };
};

template <typename T>
struct scalar_model<
    T,
    std::enable_if_t<std::is_integral_v<scalar_type<T>> && !std::is_same_v<scalar_type<T>, bool> &&
                     !std::is_same_v<scalar_type<T>, char> && !std::is_signed_v<scalar_type<T>>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_u64(const void* object, std::uint64_t& result) noexcept {
    result = static_cast<std::uint64_t>(*static_cast<const type*>(object));
    return true;
  }

  [[nodiscard]] static bool from_i64(void* object, std::int64_t source) noexcept {
    if (source < 0 || static_cast<std::uint64_t>(source) >
                          static_cast<std::uint64_t>(std::numeric_limits<type>::max())) {
      return false;
    }

    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  [[nodiscard]] static bool from_u64(void* object, std::uint64_t source) noexcept {
    if (source > static_cast<std::uint64_t>(std::numeric_limits<type>::max())) {
      return false;
    }

    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  inline static const scalar_ops value{
      scalar_kind::unsigned_integer,
      sizeof(type),
      false,
      false,
      nullptr,
      nullptr,
      &to_u64,
      nullptr,
      nullptr,
      nullptr,
      &from_i64,
      &from_u64,
      nullptr,
      nullptr,
      nullptr,
      [](std::uint64_t n) noexcept { return n <= std::numeric_limits<type>::max(); },
  };
};

template <typename T>
struct scalar_model<T, std::enable_if_t<std::is_floating_point_v<scalar_type<T>>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_f64(const void* object, double& result) noexcept {
    result = static_cast<double>(*static_cast<const type*>(object));
    return true;
  }

  [[nodiscard]] static bool from_i64(void* object, std::int64_t source) noexcept {
    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  [[nodiscard]] static bool from_u64(void* object, std::uint64_t source) noexcept {
    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  [[nodiscard]] static bool from_f64(void* object, double source) noexcept {
    *static_cast<type*>(object) = static_cast<type>(source);
    return true;
  }

  inline static const scalar_ops value{
      scalar_kind::floating_point,
      sizeof(type),
      true,
      false,
      nullptr,
      nullptr,
      nullptr,
      &to_f64,
      nullptr,
      nullptr,
      &from_i64,
      &from_u64,
      &from_f64,
      nullptr,
  };
};

template <typename T> struct scalar_model<T, std::enable_if_t<scalar_string_v<T>>> {
  using type = scalar_type<T>;

  [[nodiscard]] static bool to_string(const void* object, std::string_view& result) noexcept {
    if constexpr (owning_scalar_string_v<type>) {
      const auto& text = *static_cast<const type*>(object);
      result = std::string_view{text.data(), text.size()};
    } else if constexpr (std::is_same_v<type, std::string_view>) {
      result = *static_cast<const type*>(object);
    } else {
      result = static_cast<const identity::string_name*>(object)->view();
    }
    return true;
  }

  [[nodiscard]] static bool from_string(void* object, std::string_view source) {
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      if constexpr (owning_scalar_string_v<type>) {
        static_cast<type*>(object)->assign(source.data(), source.size());
      } else if constexpr (std::is_same_v<type, std::string_view>) {
        *static_cast<type*>(object) = source;
      } else {
        auto name = identity::string_name::try_intern(source);
        if (!name)
          return false;
        *static_cast<type*>(object) = *name;
      }

      return true;
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      return false;
    }
#endif
  }

  inline static const scalar_ops value{
      scalar_kind::string,
      sizeof(type),
      false,
      std::is_same_v<type, std::string_view>,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &to_string,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &from_string,
  };
};

} // namespace detail

/** @brief 内置标量适配。字符与字符串均借用宿主文本进行读取。 */
template <typename T>
  requires detail::scalar_supported_v<T>
struct scalar_traits<T> {
  static constexpr bool enabled = true;
  static scalar_ops operations() {
    auto ops = detail::scalar_model<T>::value;
    if constexpr (std::is_same_v<T, float>) {
      ops.to_f32 = [](const void* p, float& value) noexcept {
        value = *static_cast<const float*>(p);
        return true;
      };
      ops.from_f32 = [](void* p, float value) noexcept {
        *static_cast<float*>(p) = value;
        return true;
      };
    }
    return ops;
  }
};
} // namespace caors::meta::cap
