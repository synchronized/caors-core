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
  template <typename T> static any prepare(meta::type type, memory_resource* resource) {
    any result;
    result.type_ = std::move(type);
    result.resource_ = resource ? resource : &base::default_resource();
    result.resource_destroy_ = [](memory_resource* r, void* p) noexcept {
      memory::destroy(static_cast<T*>(p), r);
    };
    result.mode_ = any::storage_mode::resource_value;
    return result;
  }

  template <typename T, typename... A>
  static any emplace(meta::type type, memory_resource* resource, A&&... args) {
    auto result = prepare<T>(std::move(type), resource);
    result.data_ = memory::make<T>(result.resource_, std::forward<A>(args)...);
    return result;
  }

  template <typename T, typename Generate>
  static any generate(meta::type type, memory_resource* resource, Generate&& generate) {
    auto result = prepare<T>(std::move(type), resource);
    auto storage = memory::allocate_block(sizeof(T), alignof(T), result.resource_);
    // 在最终地址直接初始化不可移动对象；工厂抛异常时分配块自动释放。
    ::new (storage.data()) T(generate());
    result.data_ = storage.release();
    return result;
  }

  // 调用开始时宿主已校验。即使此时 layer 刚被摘除，也必须接管或销毁返回的地址。
  static owned_value adopt(type target, void* data, memory_resource* resource,
                           resource_destroy_fn destroy) {
    owned_value owned;
    if (data) {
      owned.type_ = std::move(target);
      owned.data_ = data;
      owned.resource_ = resource;
      owned.resource_destroy_ = destroy;
    }
    return owned;
  }

  // 原生构造结果位于最终资源存储中，转移时不复制对象。
  static owned_value take_owned(any& candidate) noexcept {
    if (candidate.mode_ != any::storage_mode::resource_value)
      return {};
    auto owned =
        adopt(candidate.type_, candidate.data_, candidate.resource_, candidate.resource_destroy_);
    candidate.data_ = nullptr;
    candidate.reset();
    return owned;
  }

public:
  /** @brief 为擦除后的原位构造器准备最终存储。回调失败或抛出时存储中不得有活对象。 */
  template <typename Init>
  static result<any> construct_at(meta::type type, memory_resource* resource, Init&& init) {
    const auto* storage = type.get_raw_ops<value_storage_ops>();
    if (!storage || !storage->layout.valid() || !storage->ops.resource_destroy)
      return unexpected{error{registration_errc::unsupported}};
    any candidate;
    candidate.type_ = type;
    candidate.resource_ = resource ? resource : &base::default_resource();
    candidate.resource_destroy_ = storage->ops.resource_destroy;
    auto block = memory::allocate_block(storage->layout.size, storage->layout.alignment,
                                        candidate.resource_);
    if (auto status = init(block.data()))
      return unexpected{status};
    candidate.data_ = block.release();
    candidate.mode_ = any::storage_mode::resource_value;
    return candidate;
  }

  /** @brief 校验目标原生类型后，在最终存储上直接构造转换结果。 */
  template <typename T, typename Generate>
  static result<any> convert(meta::type type, memory_resource* r, Generate&& fn) {
    if (!type || type.id() != static_type_id<T>())
      return unexpected{error{registration_errc::invalid_type}};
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
