// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/storage_ops.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/default_resource.h"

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
  explicit erased_storage(
      caors::memory::memory_resource& resource = memory::default_resource()) noexcept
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
    emplace_erased(storage_ops_for<T>(), [&](void* p) {
      std::construct_at(static_cast<T*>(p), std::forward<Args>(args)...);
      return true;
    }, std::type_identity<T>{});
    return *static_cast<T*>(data_);
  }

  /** @brief 按借用的静态操作表构造。init 成功时在目标地址留下活对象，失败或异常时保持原值。 */
  template <typename Init> bool emplace_erased(const storage_ops& ops, Init&& init) {
    return emplace_erased(ops, init, std::type_identity<void>{});
  }

  /** @brief 已知原生类型时先校验布局。布局不符返回 false，保留原值并跳过 init。 */
  template <typename Init, typename T>
  bool emplace_erased(const storage_ops& ops, Init&& init, std::type_identity<T>) {
    if constexpr (!std::is_void_v<T>) {
      if (ops.size != sizeof(T) || ops.alignment != alignof(T))
        return false;
    }
    if (ops_) {
      erased_storage candidate(*resource_);
      if (!candidate.construct_empty<T>(ops, init))
        return false;
      reset();
      take(candidate);
      return true;
    }
    return construct_empty<T>(ops, init);
  }

  /** @brief 销毁当前对象，释放其堆存储，保留资源供下次构造使用。 */
  void reset() noexcept {
    if (const auto* ops = std::exchange(ops_, nullptr)) {
      auto* object = std::exchange(data_, nullptr);
      ops->destroy(object);
      if (object != bytes_)
        resource_->deallocate(object, ops->size, ops->alignment);
    }
  }
  /** @brief 返回由当前句柄借用的堆存储资源。 */
  [[nodiscard]] caors::memory::memory_resource& resource() const noexcept { return *resource_; }
  /** @brief 返回当前对象的借用指针，空存储返回空指针。 */
  [[nodiscard]] void* data() noexcept { return data_; }
  /** @brief 返回当前对象的只读借用指针，空存储返回空指针。 */
  [[nodiscard]] const void* data() const noexcept { return data_; }

private:
  static constexpr std::size_t inline_size = 32;
  template <typename T, typename Init> bool construct_empty(const storage_ops& ops, Init& init) {
    // 已知的大对象不实例化内联构造；完全擦除的调用通过操作表判定实际布局。
    using layout = std::conditional_t<std::is_void_v<T>, std::byte, T>;
    if constexpr (sizeof(layout) <= inline_size && alignof(layout) <= alignof(std::max_align_t)) {
      if (ops.size <= inline_size && ops.alignment <= alignof(std::max_align_t) &&
          ops.relocate_nothrow) {
        if (!init(bytes_))
          return false;
        data_ = bytes_;
        ops_ = &ops;
        return true;
      }
    }
    auto block = memory::allocate_block(ops.size, ops.alignment, resource_);
    if (!init(block.data()))
      return false;
    data_ = block.release().data;
    ops_ = &ops;
    return true;
  }

  void take(erased_storage& other) noexcept {
    ops_ = std::exchange(other.ops_, nullptr);
    data_ = std::exchange(other.data_, nullptr);
    if (data_ == other.bytes_) {
      ops_->relocate_nothrow(bytes_, data_);
      data_ = bytes_;
    }
  }

  alignas(std::max_align_t) std::byte bytes_[inline_size];
  caors::memory::memory_resource* resource_;
  const storage_ops* ops_ = nullptr;
  void* data_ = nullptr;
};

} // namespace caors::core
