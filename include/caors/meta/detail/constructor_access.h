// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_CONSTRUCTOR_ACCESS_H_
#define CAORS_META_DETAIL_CONSTRUCTOR_ACCESS_H_

#include "caors/base/result.h"
#include "caors/meta/error.h"
#include "caors/meta/value/any.h"

namespace caors::meta {
class native_construction;
namespace detail {
/** @brief 在 Any 的最终存储上构造对象。对象一经构造即由返回值持有。 */
struct constructor_access {
private:
  friend class meta::native_construction;
  template <typename, typename, typename> friend struct accessor_property_model;
  template <typename T, typename... A>
  static any emplace(meta::type type, memory_resource* resource, A&&... args) {
    auto result = construct_at(type, resource, [&](void* dest) {
      base::allocator<T>{resource ? resource : &base::default_resource()}.construct(
          static_cast<T*>(dest), std::forward<A>(args)...);
      return error{};
    });
    return result ? std::move(*result) : any{};
  }

public:
  template <typename T, typename Generate>
  static any generate(meta::type type, memory_resource* resource, Generate&& generate) {
    auto result = construct_at(type, resource, [&](void* dest) {
      ::new (dest) T(generate());
      return error{};
    });
    return result ? std::move(*result) : any{};
  }

private:
  static any adopt(type target, void* data, memory_resource* resource,
                   void (*destroy)(memory_resource*, void*) noexcept) {
    if (!data)
      return {};
    struct factory_deleter {
      memory_resource* resource;
      void (*destroy)(memory_resource*, void*) noexcept;
      void operator()(void* object) const noexcept { destroy(resource, object); }
    };
    using owner = std::unique_ptr<void, factory_deleter>;
    owner object{data, factory_deleter{resource, destroy}};
    any result(target, resource);
    result.storage_.emplace<owner>(std::move(object));
    result.factory_object_ = data;
    return result;
  }

public:
  /** @brief 为擦除后的原位构造器准备最终存储。回调失败或抛出时存储中不得有活对象。 */
  template <typename Init>
  static result<any> construct_at(meta::type type, memory_resource* resource, Init&& init) {
    const auto* storage = type.storage_ops();
    if (!storage)
      return unexpected{error{registration_errc::unsupported}};
    any candidate(type, resource);
    error status;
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
  static result<any> convert(meta::type type, memory_resource* r, Generate&& fn) {
    if (!type || type.id() != static_type_id<T>())
      return unexpected{error{registration_errc::invalid_type}};
    if (!type.storage_ops())
      return unexpected{error{registration_errc::unsupported}};
    using R = std::invoke_result_t<Generate&>;
    if constexpr (std::same_as<R, T>) {
      return generate<T>(std::move(type), r, std::forward<Generate>(fn));
    } else {
      static_assert(std::same_as<R, result<T, typename R::error_type>>);
      auto value = fn();
      if (!value)
        return unexpected{error{std::move(value).error()}};
      if constexpr (std::is_move_constructible_v<T>)
        return emplace<T>(std::move(type), r, std::move(*value));
      else
        return emplace<T>(std::move(type), r, std::as_const(*value));
    }
  }
};

} // namespace detail
} // namespace caors::meta

#endif
