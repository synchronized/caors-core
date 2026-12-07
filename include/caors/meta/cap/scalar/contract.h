// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/identity/runtime/type_id.h"
#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <variant>

namespace caors::meta::cap {

/** @brief 可直接按序列化标量语义处理的 C++ 类型分类。 */
enum class scalar_kind {
  none,
  boolean,
  character,
  signed_integer,
  unsigned_integer,
  floating_point,
  string,
};

/** @brief 标量协议允许精确读写的六种规范类型。 */
template <typename T>
concept canonical_scalar =
    std::same_as<T, bool> || std::same_as<T, std::int64_t> || std::same_as<T, std::uint64_t> ||
    std::same_as<T, float> || std::same_as<T, double> || std::same_as<T, std::string_view>;

/** @brief 一种规范类型的精确读写操作；缺失的方向用空指针表示。 */
template <canonical_scalar T> struct scalar_access {
  using reader_type = bool (*)(const void*, T&) noexcept;
  using writer_type = bool (*)(void*, T);
  reader_type read{};
  writer_type write{};
};
/** @brief 当前绑定选定的操作类型；空绑定没有可用操作。 */
using scalar_operations =
    std::variant<std::monostate, scalar_access<bool>, scalar_access<std::int64_t>,
                 scalar_access<std::uint64_t>, scalar_access<float>, scalar_access<double>,
                 scalar_access<std::string_view>>;

/** @brief 标量类型的基础类型擦除转换函数表。 */
struct scalar_ops {
  using to_bool_fn = bool (*)(const void*, bool&) noexcept;
  using to_i64_fn = bool (*)(const void*, std::int64_t&) noexcept;
  using to_u64_fn = bool (*)(const void*, std::uint64_t&) noexcept;
  using to_f64_fn = bool (*)(const void*, double&) noexcept;
  using to_string_fn = bool (*)(const void*, std::string_view&) noexcept;
  using from_bool_fn = bool (*)(void*, bool) noexcept;
  using from_i64_fn = bool (*)(void*, std::int64_t) noexcept;
  using from_u64_fn = bool (*)(void*, std::uint64_t) noexcept;
  using from_f64_fn = bool (*)(void*, double) noexcept;
  using from_string_fn = bool (*)(void*, std::string_view);

  scalar_kind kind = scalar_kind::none;
  std::size_t size = 0;
  bool is_signed = false;
  bool string_borrows_input = false;
  to_bool_fn to_bool = nullptr;
  to_i64_fn to_i64 = nullptr;
  to_u64_fn to_u64 = nullptr;
  to_f64_fn to_f64 = nullptr;
  to_string_fn to_string = nullptr;
  from_bool_fn from_bool = nullptr;
  from_i64_fn from_i64 = nullptr;
  from_u64_fn from_u64 = nullptr;
  from_f64_fn from_f64 = nullptr;
  from_string_fn from_string = nullptr;
  /** @brief 以原生类型的取值范围预检同符号整数，不接触目标对象。 */
  bool (*accept_i64)(std::int64_t) noexcept = nullptr;
  bool (*accept_u64)(std::uint64_t) noexcept = nullptr;

  /** @brief 精确读写单精度，不经过 double 中转。 */
  bool (*to_f32)(const void*, float&) noexcept = nullptr;
  bool (*from_f32)(void*, float) noexcept = nullptr;

  /** @brief 从当前绑定取得精确操作；旧格式的转换函数不参与规范类型选择。 */
  [[nodiscard]] scalar_operations typed() const noexcept {
    switch (kind) {
    case scalar_kind::boolean:
      return scalar_access<bool>{to_bool, from_bool};
    case scalar_kind::signed_integer:
      return scalar_access<std::int64_t>{to_i64, from_i64};
    case scalar_kind::unsigned_integer:
      return scalar_access<std::uint64_t>{to_u64, from_u64};
    case scalar_kind::floating_point:
      if (to_f32 || from_f32)
        return scalar_access<float>{to_f32, from_f32};
      return scalar_access<double>{to_f64, from_f64};
    case scalar_kind::character:
    case scalar_kind::string:
      return scalar_access<std::string_view>{to_string, from_string};
    default:
      return std::monostate{};
    }
  }

  /** @brief 判断当前绑定的规范类型，区分单精度与双精度。 */
  template <canonical_scalar T> [[nodiscard]] bool holds() const noexcept {
    return std::holds_alternative<scalar_access<T>>(typed());
  }

  /** @brief 获取精确读函数；规范类型不符或只有写操作时返回空指针。 */
  template <canonical_scalar T>
  [[nodiscard]] typename scalar_access<T>::reader_type reader() const noexcept {
    const auto ops = typed();
    const auto* selected = std::get_if<scalar_access<T>>(&ops);
    return selected ? selected->read : nullptr;
  }

  /** @brief 获取精确写函数；规范类型不符或只有读操作时返回空指针。 */
  template <canonical_scalar T>
  [[nodiscard]] typename scalar_access<T>::writer_type writer() const noexcept {
    const auto ops = typed();
    const auto* selected = std::get_if<scalar_access<T>>(&ops);
    return selected ? selected->write : nullptr;
  }

  [[nodiscard]] bool valid() const noexcept {
    return std::visit(
        [](auto ops) {
          if constexpr (requires { ops.read; })
            return ops.read || ops.write;
          else
            return false;
        },
        typed());
  }
};

/** @brief 构造器接收已经检查过的规范值。文本仅在调用期间有效。 */
using scalar_value =
    std::variant<bool, std::int64_t, std::uint64_t, float, double, std::string_view>;
/** @brief 可选的原位构造操作。成功后存储中有一个原生对象，失败或抛出时没有活对象。 */
struct scalar_data {
  identity::type_id native_id{};
  error (*construct)(void*, scalar_value) = nullptr;
};

template <typename T> struct scalar_traits;
class scalar_facade;
template <access> class scalar_view;
/** @brief 标量协议。类型句柄描述分类，实例视图按规范类型精确读写。 */
struct scalar {
  template <typename T> using traits_type = scalar_traits<T>;
  using ops_type = scalar_ops;
  using data_type = scalar_data;
  using facade_type = scalar_facade;
  template <access A> using view_type = scalar_view<A>;
  static bool validate(const binding<scalar>& b) noexcept {
    return b.ops.valid() && (static_cast<bool>(b.data.native_id) == (b.data.construct != nullptr));
  }
};

} // namespace caors::meta::cap
