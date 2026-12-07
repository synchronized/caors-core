// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/memory/default_resource.h"
#include "caors/meta/error.h"
#include "caors/meta/value/any.h"

#include <concepts>
#include <new>
#include <type_traits>
#include <utility>

namespace caors::meta {
class construction;
namespace detail {
struct construction_data;
/** @brief 在 Any 的最终存储上构造对象。对象一经构造即由返回值持有。 */
struct any_construction {
  template <typename T, typename Generate>
  static any generate(meta::type type, caors::memory::memory_resource* resource,
                      Generate&& generate) {
    auto result = construct_at<T>(type, resource, [&](void* dest) {
      ::new (dest) T(generate());
      return error{};
    });
    return result ? std::move(*result) : any{};
  }

  /** @brief 为擦除后的原位构造器准备最终存储。回调失败或抛出时存储中不得有活对象。 */
  template <typename T = void, typename Init>
  static result<any> construct_at(meta::type type, caors::memory::memory_resource* resource,
                                  Init&& init) {
    const auto* storage = type.storage_ops();
    if (!storage)
      return unexpected{error{registration_errc::unsupported}};
    any candidate(type, resource);
    error status;
    if constexpr (!std::is_void_v<T>) {
      if (storage->size != sizeof(T) || storage->alignment != alignof(T))
        return unexpected{error{registration_errc::invalid_type}};
    }
    candidate.storage_.emplace_erased(*storage, [&](void* dest) {
      status = init(dest);
      return !status;
    });
    if (status)
      return unexpected{status};
    return candidate;
  }

  /** @brief 校验目标原生类型后，在最终存储上直接构造转换结果。 */
  template <typename T, typename Generate>
  static result<any> convert(meta::type type, caors::memory::memory_resource* resource,
                             Generate&& fn) {
    if (!type || type.id() != type_id_of<T>())
      return unexpected{error{registration_errc::invalid_type}};
    if (!type.storage_ops())
      return unexpected{error{registration_errc::unsupported}};
    return from_factory<T>(std::move(type), resource, std::forward<Generate>(fn));
  }

private:
  friend class meta::construction;
  friend struct construction_data;

  template <typename T, typename... A>
  static any emplace(meta::type type, caors::memory::memory_resource* resource, A&&... args) {
    auto result = construct_at<T>(type, resource, [&](void* dest) {
      memory::allocator<T>{resource ? resource : &memory::default_resource()}.construct(
          static_cast<T*>(dest), std::forward<A>(args)...);
      return error{};
    });
    return result ? std::move(*result) : any{};
  }

  static any adopt(type target, void* data, caors::memory::memory_resource* resource,
                   void (*destroy)(caors::memory::memory_resource*, void*) noexcept);

  template <typename T, typename Generate>
  static result<any> from_factory(meta::type type, caors::memory::memory_resource* resource,
                                  Generate&& fn) {
    using R = std::invoke_result_t<Generate&>;
    if constexpr (std::same_as<R, T>) {
      return generate<T>(std::move(type), resource, std::forward<Generate>(fn));
    } else {
      static_assert(std::same_as<R, result<T, typename R::error_type>>);
      auto value = fn();
      if (!value)
        return unexpected{error{std::move(value).error()}};
      if constexpr (std::is_move_constructible_v<T>)
        return emplace<T>(std::move(type), resource, std::move(*value));
      else
        return emplace<T>(std::move(type), resource, std::as_const(*value));
    }
  }
};

} // namespace detail
} // namespace caors::meta
