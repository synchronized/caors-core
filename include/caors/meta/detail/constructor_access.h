// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_CONSTRUCTOR_ACCESS_H_
#define CAORS_META_DETAIL_CONSTRUCTOR_ACCESS_H_

#include "caors/meta/value/any.h"

namespace caors::meta {
enum class construction_source;
template <typename, construction_source> class annotated_construction;
namespace detail {
/** @brief 在 Any 的最终存储上构造对象。对象一经构造即由返回值持有。 */
struct constructor_access {
private:
  template <typename, construction_source> friend class meta::annotated_construction;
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
};

} // namespace detail
} // namespace caors::meta

#endif
