// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_ERASED_STORAGE_H_
#define CAORS_CORE_ERASED_STORAGE_H_

#include "caors/memory/resource.h"

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::core {

/**
 * @brief 拥有单个类型擦除的对象。对象须可无异常析构，调用方负责记录其类型。
 *
 * 移动句柄会搬迁内联对象，堆对象的地址稳定。资源和提供具体类型操作的模块须活过对象。
 */
class erased_storage final {
public:
  explicit erased_storage(memory_resource& resource = base::default_resource()) noexcept
      : resource_(&resource) {}
  erased_storage(const erased_storage&) = delete;
  erased_storage& operator=(const erased_storage&) = delete;
  erased_storage(erased_storage&& other) noexcept : resource_(other.resource_) { take(other); }
  erased_storage& operator=(erased_storage&& other) noexcept {
    if (this != &other) {
      erased_storage incoming(std::move(other));
      reset();
      resource_ = incoming.resource_;
      take(incoming);
    }
    return *this;
  }
  ~erased_storage() { reset(); }

  /** @brief 原位构造新值并返回借用。构造失败保留原值，参数可引用原值。 */
  template <typename T, typename... Args>
    requires std::is_nothrow_destructible_v<T> && std::is_object_v<T> && (!std::is_array_v<T>) &&
             std::is_same_v<T, std::remove_cv_t<T>>
  T& emplace(Args&&... args) {
    if (!ops_) {
      return construct<T>(std::forward<Args>(args)...);
    }
    erased_storage candidate(*resource_);
    candidate.construct<T>(std::forward<Args>(args)...);
    reset();
    take(candidate);
    return *static_cast<T*>(data_);
  }

  /** @brief 销毁当前对象，释放其堆存储，保留资源供下次构造使用。 */
  void reset() noexcept {
    if (const auto* ops = std::exchange(ops_, nullptr)) {
      ops->destroy(std::exchange(data_, nullptr), *resource_);
    }
  }
  /** @brief 返回由当前句柄借用的堆存储资源。 */
  [[nodiscard]] memory_resource& resource() const noexcept { return *resource_; }
  /** @brief 返回当前对象的借用指针，空存储返回空指针。 */
  [[nodiscard]] void* data() noexcept { return data_; }
  /** @brief 返回当前对象的只读借用指针，空存储返回空指针。 */
  [[nodiscard]] const void* data() const noexcept { return data_; }

private:
  static constexpr std::size_t inline_size = 32;
  template <typename T>
  static constexpr bool fits_inline =
      sizeof(T) <= inline_size && alignof(T) <= alignof(std::max_align_t) &&
      std::is_nothrow_move_constructible_v<T>;
  struct operations {
    void (*destroy)(void*, memory_resource&) noexcept;
    void* (*transfer)(void*, std::byte*) noexcept;
  };
  template <typename T> static const operations& model() noexcept {
    static constexpr operations table{
        [](void* address, [[maybe_unused]] memory_resource& resource) noexcept {
          std::destroy_at(static_cast<T*>(address));
          if constexpr (!fits_inline<T>) {
            resource.deallocate(address, sizeof(T), alignof(T));
          }
        },
        [](void* address, [[maybe_unused]] std::byte* bytes) noexcept -> void* {
          if constexpr (fits_inline<T>) {
            auto* source = static_cast<T*>(address);
            T* target = std::construct_at(reinterpret_cast<T*>(bytes), std::move(*source));
            std::destroy_at(source);
            return target;
          } else {
            return address;
          }
        }};
    return table;
  }

  template <typename T, typename... Args> T& construct(Args&&... args) {
    if constexpr (fits_inline<T>) {
      data_ = std::construct_at(reinterpret_cast<T*>(bytes_), std::forward<Args>(args)...);
    } else {
      auto block = memory::allocate_block(sizeof(T), alignof(T), resource_);
      data_ = std::construct_at(static_cast<T*>(block.data()), std::forward<Args>(args)...);
      (void)block.release();
    }
    ops_ = &model<T>();
    return *static_cast<T*>(data_);
  }

  void take(erased_storage& other) noexcept {
    ops_ = std::exchange(other.ops_, nullptr);
    if (ops_) {
      data_ = ops_->transfer(std::exchange(other.data_, nullptr), bytes_);
    }
  }

  alignas(std::max_align_t) std::byte bytes_[inline_size];
  memory_resource* resource_;
  const operations* ops_ = nullptr;
  void* data_ = nullptr;
};

} // namespace caors::core

#endif
