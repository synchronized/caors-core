// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_NATIVE_IDENTITY_H_
#define CAORS_BASE_NATIVE_IDENTITY_H_

#include "caors/base/result.h"
#include "caors/base/type_id.h"
#include "caors/export.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace caors::traits {
template <typename T, typename> struct type_identity;
}

namespace caors::base {

/** @brief 原生身份登记结果。冲突保留先前的声明，所有失败结果的编号均为零。 */
enum class native_identity_status { ok, invalid, incompatible, duplicate_guid };

/** @brief 显式共享类型的进程编号及登记结果。 */
using native_type_registration = result<type_id, native_identity_status>;

namespace detail {

/** @brief 共享声明的布局、ABI 修订号及稳定 GUID 字节。全零 GUID 表示未指定。 */
struct native_identity_descriptor {
  std::size_t size;
  std::size_t alignment;
  std::uint32_t abi;
  std::array<std::uint8_t, 16> stable;
  bool operator==(const native_identity_descriptor&) const = default;
};

/** @brief 单一 Runtime 内的登记编号和状态。 */
struct native_registration {
  std::uint64_t id;
  native_identity_status outcome;
};

/** @brief 借用已编码的共享键至调用返回。并发首次登记复制文本，分配异常时可重试。 */
[[nodiscard]] CAORS_API native_registration
intern_native_identity(const char* key, std::size_t length, native_identity_descriptor descriptor);

// 原子带长度，指针保留目标 cv。用户声明中的标点不能伪造结构节点。
template <typename T> struct identity_key;
template <typename T>
  requires requires { sizeof(T); } && requires {
    { traits::type_identity<T, void>::shared_key } -> std::convertible_to<std::string_view>;
    requires(!std::string_view{traits::type_identity<T, void>::shared_key}.empty());
  }
struct identity_key<T> {
  static std::string encode() {
    const std::string_view atom = traits::type_identity<T, void>::shared_key;
    return "A" + std::to_string(atom.size()) + ":" + std::string(atom);
  }
  static native_identity_descriptor descriptor() {
    using declaration = traits::type_identity<T, void>;
    native_identity_descriptor result{sizeof(T), alignof(T), 1, {}};
    if constexpr (requires { declaration::guid(); })
      result.stable = declaration::guid().value.bytes();
    if constexpr (requires { declaration::abi_revision; })
      result.abi = declaration::abi_revision;
    return result;
  }
};
template <typename T> inline constexpr std::string_view builtin_key{};
template <> inline constexpr std::string_view builtin_key<bool> = "bool";
template <> inline constexpr std::string_view builtin_key<char> = "char";
template <> inline constexpr std::string_view builtin_key<wchar_t> = "wchar_t";
template <> inline constexpr std::string_view builtin_key<char8_t> = "char8_t";
template <> inline constexpr std::string_view builtin_key<char16_t> = "char16_t";
template <> inline constexpr std::string_view builtin_key<char32_t> = "char32_t";
template <> inline constexpr std::string_view builtin_key<signed char> = "signed char";
template <> inline constexpr std::string_view builtin_key<unsigned char> = "unsigned char";
template <> inline constexpr std::string_view builtin_key<short> = "short";
template <> inline constexpr std::string_view builtin_key<unsigned short> = "unsigned short";
template <> inline constexpr std::string_view builtin_key<int> = "int";
template <> inline constexpr std::string_view builtin_key<unsigned int> = "unsigned int";
template <> inline constexpr std::string_view builtin_key<long> = "long";
template <> inline constexpr std::string_view builtin_key<unsigned long> = "unsigned long";
template <> inline constexpr std::string_view builtin_key<long long> = "long long";
template <>
inline constexpr std::string_view builtin_key<unsigned long long> = "unsigned long long";
template <> inline constexpr std::string_view builtin_key<float> = "float";
template <> inline constexpr std::string_view builtin_key<double> = "double";
template <> inline constexpr std::string_view builtin_key<long double> = "long double";
template <> inline constexpr std::string_view builtin_key<std::nullptr_t> = "std::nullptr_t";

template <typename T>
  requires(!builtin_key<T>.empty())
struct identity_key<T> {
  static std::string encode() {
    return "B" + std::to_string(builtin_key<T>.size()) + ":" + std::string{builtin_key<T>};
  }
  static native_identity_descriptor descriptor() { return {sizeof(T), alignof(T), 1, {}}; }
};

template <typename T>
concept encodable = requires { identity_key<T>::encode(); };
template <encodable T> native_registration register_type();

// 模板实参和指针目标都保留各自的 cv；只有最外层类型允许规整。
template <typename T>
  requires encodable<std::remove_cv_t<T>>
std::string qualified_key() {
  std::string key;
  if constexpr (std::is_const_v<T>)
    key += 'C';
  if constexpr (std::is_volatile_v<T>)
    key += 'V';
  return key + identity_key<std::remove_cv_t<T>>::encode();
}

template <typename First, typename Second>
  requires encodable<std::remove_cv_t<First>> && encodable<std::remove_cv_t<Second>>
struct identity_key<std::pair<First, Second>> {
  static native_identity_status register_dependencies() {
    const auto first = register_type<std::remove_cv_t<First>>();
    if (first.outcome != native_identity_status::ok)
      return first.outcome;
    return register_type<std::remove_cv_t<Second>>().outcome;
  }
  static std::string encode() { return "T2" + qualified_key<First>() + qualified_key<Second>(); }
  static native_identity_descriptor descriptor() {
    using type = std::pair<First, Second>;
    return {sizeof(type), alignof(type), 1, {}};
  }
};
template <typename T>
  requires encodable<std::remove_cv_t<T>>
struct identity_key<T*> {
  static native_identity_status register_dependencies() {
    return register_type<std::remove_cv_t<T>>().outcome;
  }
  static std::string encode() { return "P" + qualified_key<T>(); }
  static native_identity_descriptor descriptor() { return {sizeof(T*), alignof(T*), 1, {}}; }
};

template <encodable T> native_registration register_type() {
  using key = identity_key<T>;
  static const native_registration result = []() -> native_registration {
    if constexpr (requires { key::register_dependencies(); }) {
      const auto dependencies = key::register_dependencies();
      if (dependencies != native_identity_status::ok)
        return {0, dependencies};
    }
    // 前缀与编译器生成的旧 C++ 类型名分域；嵌套节点只携带自身编码。
    const auto encoded = "!" + key::encode();
    return intern_native_identity(encoded.data(), encoded.size(), key::descriptor());
  }();
  return result;
}

} // namespace detail

/** @brief 可在一个 Runtime 的多个模块间共享身份的完整类型，忽略最外层 cv/ref。 */
template <typename T>
concept shared_native_type = detail::encodable<std::remove_cvref_t<T>>;

/** @brief 登记显式共享键，或返回本模块缓存的结果。首次登记可能抛出分配异常，随后可以重试。 */
template <shared_native_type T> [[nodiscard]] native_type_registration type_id_of() {
  const auto result = detail::register_type<std::remove_cvref_t<T>>();
  if (result.outcome != native_identity_status::ok)
    return unexpected{result.outcome};
  return type_id{result.id};
}

} // namespace caors::base

#endif
