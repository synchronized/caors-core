// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_WRAPPER_STD_H_
#define CAORS_META_CAP_WRAPPER_STD_H_

#include "caors/config.h"
#include "caors/memory/resource.h"
#include "caors/memory/unique_ptr.h"
#include "caors/meta/cap/wrapper/traits.h"

#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

namespace caors::meta::cap {

namespace detail {

template <typename T, typename Deleter> struct unique_ptr_wrapper_access_base {
  using wrapped_type = std::remove_cv_t<T>;
  using pointer_type = typename std::unique_ptr<T, Deleter>::pointer;
  using pointer = std::unique_ptr<T, Deleter>;

  [[nodiscard]] static const wrapped_type* value(const pointer& source) noexcept {
    return source.get();
  }

  [[nodiscard]] static wrapped_type* mutable_value(pointer& source) noexcept {
    return source.get();
  }

  [[nodiscard]] static bool has_value(const pointer& source) noexcept {
    return static_cast<bool>(source);
  }

  static bool reset(pointer& source) noexcept {
    source.reset();
    return true;
  }

  static bool ensure_value(pointer& source) {
    if (source) {
      return true;
    }

    if constexpr (std::is_default_constructible_v<wrapped_type> &&
                  std::is_convertible_v<wrapped_type*, pointer_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source.reset(new wrapped_type());
      } catch (...) {
        return false;
      }
#else
      if constexpr (!std::is_nothrow_default_constructible_v<wrapped_type>) {
        return false;
      } else {
        wrapped_type* value = new (std::nothrow) wrapped_type();
        if (value == nullptr) {
          return false;
        }
        source.reset(value);
      }
#endif
      return static_cast<bool>(source);
    } else {
      return false;
    }
  }

  static bool ensure_value(pointer& source, caors::memory::memory_resource*) {
    return ensure_value(source);
  }

  static bool set_value(pointer& source, wrapped_type* value) noexcept {
    if (value == nullptr) {
      return false;
    }

    if constexpr (std::is_convertible_v<wrapped_type*, pointer_type>) {
      source.reset(value);
      return static_cast<bool>(source);
    } else {
      return false;
    }
  }
};

} // namespace detail

template <typename T, typename Deleter> struct wrapper_traits<std::unique_ptr<T, Deleter>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = true;
  static constexpr wrapper_semantics semantics = wrapper_semantics::inline_value;
  using wrapped_type = std::remove_cv_t<T>;
};

template <typename T, typename Deleter>
struct wrapper_access<std::unique_ptr<T, Deleter>>
    : detail::unique_ptr_wrapper_access_base<T, Deleter> {};

template <typename T>
struct wrapper_access<std::unique_ptr<T, caors::memory::erased_deleter<T>>>
    : detail::unique_ptr_wrapper_access_base<T, caors::memory::erased_deleter<T>> {
  using base = detail::unique_ptr_wrapper_access_base<T, caors::memory::erased_deleter<T>>;
  using wrapped_type = typename base::wrapped_type;
  using pointer_type = typename base::pointer_type;
  using pointer = std::unique_ptr<T, caors::memory::erased_deleter<T>>;

  static bool reset(pointer& source) noexcept {
    source.reset();
    source.get_deleter().reset();
    return true;
  }

  static bool ensure_value(pointer& source) {
    if (source) {
      return true;
    }

    source.get_deleter().reset();
    return base::ensure_value(source);
  }

  static bool ensure_value(pointer& source, caors::memory::memory_resource* resource) {
    if (source) {
      return true;
    }

    if (resource == nullptr) {
      return ensure_value(source);
    }

    if constexpr (std::is_default_constructible_v<wrapped_type> &&
                  std::is_convertible_v<wrapped_type*, pointer_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        wrapped_type* value = caors::memory::make<wrapped_type>(resource);
        source.get_deleter().reset(resource, [](void* user_data, void* stored) noexcept {
          caors::memory::destroy(static_cast<wrapped_type*>(stored),
                                 static_cast<caors::memory::memory_resource*>(user_data));
        });
        source.reset(value);
      } catch (...) {
        return false;
      }
#else
      if constexpr (!std::is_nothrow_default_constructible_v<wrapped_type>) {
        return false;
      } else {
        wrapped_type* value = caors::memory::make<wrapped_type>(resource);
        if (value == nullptr) {
          return false;
        }
        source.get_deleter().reset(resource, [](void* user_data, void* stored) noexcept {
          caors::memory::destroy(static_cast<wrapped_type*>(stored),
                                 static_cast<caors::memory::memory_resource*>(user_data));
        });
        source.reset(value);
      }
#endif
      return static_cast<bool>(source);
    } else {
      return false;
    }
  }

  static bool set_value(pointer& source, wrapped_type* value) noexcept {
    if (value == nullptr) {
      return false;
    }

    if constexpr (std::is_convertible_v<wrapped_type*, pointer_type>) {
      source.reset();
      source.get_deleter().reset();
      source.reset(value);
      return static_cast<bool>(source);
    } else {
      return false;
    }
  }

  static bool set_value(pointer& source, wrapped_type* value,
                        const wrapper_set_context& context) noexcept {
    if (value == nullptr) {
      return false;
    }

    if (!context.valid()) {
      return set_value(source, value);
    }

    source.reset();
    source.get_deleter().reset(context.user_data, context.destroy);
    source.reset(value);
    return static_cast<bool>(source);
  }
};

template <typename T> struct wrapper_traits<std::shared_ptr<T>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = true;
  static constexpr wrapper_semantics semantics = wrapper_semantics::inline_value;
  using wrapped_type = std::remove_cv_t<T>;
};

template <typename T> struct wrapper_access<std::shared_ptr<T>> {
  using wrapped_type = std::remove_cv_t<T>;

  [[nodiscard]] static const wrapped_type* value(const std::shared_ptr<T>& source) noexcept {
    return source.get();
  }

  [[nodiscard]] static wrapped_type* mutable_value(std::shared_ptr<T>& source) noexcept {
    return source.get();
  }

  [[nodiscard]] static bool has_value(const std::shared_ptr<T>& source) noexcept {
    return static_cast<bool>(source);
  }

  static bool reset(std::shared_ptr<T>& source) noexcept {
    source.reset();
    return true;
  }

  static bool ensure_value(std::shared_ptr<T>& source) {
    if (source) {
      return true;
    }

    if constexpr (std::is_default_constructible_v<wrapped_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source = std::make_shared<wrapped_type>();
      } catch (...) {
        return false;
      }
#else
      return false;
#endif
      return static_cast<bool>(source);
    } else {
      return false;
    }
  }

  static bool ensure_value(std::shared_ptr<T>& source, caors::memory::memory_resource* resource) {
    if (source) {
      return true;
    }

    if (resource == nullptr) {
      return ensure_value(source);
    }

    if constexpr (std::is_default_constructible_v<wrapped_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source =
            std::allocate_shared<wrapped_type>(caors::memory::allocator<wrapped_type>{resource});
      } catch (...) {
        return false;
      }
      return static_cast<bool>(source);
#else
      (void)source;
      (void)resource;
      return false;
#endif
    } else {
      return false;
    }
  }

  static bool set_value(std::shared_ptr<T>& source, wrapped_type* value) {
    if (value == nullptr) {
      return false;
    }

#if CAORS_HAS_EXCEPTIONS
    try {
      source.reset(value);
    } catch (...) {
      return false;
    }
    return static_cast<bool>(source);
#else
    (void)source;
    (void)value;
    return false;
#endif
  }

  static bool set_value(std::shared_ptr<T>& source, wrapped_type* value,
                        const wrapper_set_context& context) {
    if (value == nullptr || !context.valid()) {
      return set_value(source, value);
    }

#if CAORS_HAS_EXCEPTIONS
    try {
      source = std::shared_ptr<T>(value, [context](wrapped_type* stored) noexcept {
        if (stored == nullptr) {
          return;
        }

        if constexpr (std::is_polymorphic_v<wrapped_type>) {
          context.destroy(context.user_data, dynamic_cast<void*>(stored));
        } else {
          context.destroy(context.user_data, stored);
        }
      });
    } catch (...) {
      return false;
    }
    return static_cast<bool>(source);
#else
    (void)source;
    (void)value;
    (void)context;
    return false;
#endif
  }
};

/** @brief `std::weak_ptr` 只标记为不支持的 wrapper，不默认暴露内部值。 */
template <typename T> struct wrapper_traits<std::weak_ptr<T>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = true;
  static constexpr wrapper_semantics semantics = wrapper_semantics::unsupported;
  using wrapped_type = std::remove_cv_t<T>;
};

template <typename T> struct wrapper_traits<std::optional<T>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = true;
  static constexpr wrapper_semantics semantics = wrapper_semantics::inline_value;
  using wrapped_type = std::remove_cv_t<T>;
};

template <typename T> struct wrapper_access<std::optional<T>> {
  using wrapped_type = std::remove_cv_t<T>;

  [[nodiscard]] static const wrapped_type* value(const std::optional<T>& source) noexcept {
    return source.has_value() ? std::addressof(*source) : nullptr;
  }

  [[nodiscard]] static wrapped_type* mutable_value(std::optional<T>& source) noexcept {
    return source.has_value() ? std::addressof(*source) : nullptr;
  }

  [[nodiscard]] static bool has_value(const std::optional<T>& source) noexcept {
    return source.has_value();
  }

  static bool reset(std::optional<T>& source) noexcept {
    source.reset();
    return true;
  }

  static bool ensure_value(std::optional<T>& source) {
    if (source.has_value()) {
      return true;
    }

    if constexpr (std::is_default_constructible_v<wrapped_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source.emplace();
      } catch (...) {
        return false;
      }
#else
      if constexpr (!std::is_nothrow_default_constructible_v<wrapped_type>) {
        return false;
      } else {
        source.emplace();
      }
#endif
      return source.has_value();
    } else {
      return false;
    }
  }

  static bool ensure_value(std::optional<T>& source, caors::memory::memory_resource* resource) {
    if (source.has_value()) {
      return true;
    }

    if (resource == nullptr) {
      return ensure_value(source);
    }

    if constexpr (std::uses_allocator_v<wrapped_type, caors::memory::allocator<wrapped_type>>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        caors::memory::allocator<wrapped_type> allocator{resource};
        auto args = std::uses_allocator_construction_args<wrapped_type>(allocator);
        std::apply(
            [&source](auto&&... construction_args) {
              source.emplace(std::forward<decltype(construction_args)>(construction_args)...);
            },
            std::move(args));
      } catch (...) {
        return false;
      }
      return source.has_value();
#else
      return false;
#endif
    } else {
      return ensure_value(source);
    }
  }

  static bool emplace_value(std::optional<T>& source, wrapped_type* value) {
    if (value == nullptr) {
      return false;
    }

    if constexpr (std::is_move_constructible_v<wrapped_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source.emplace(std::move(*value));
      } catch (...) {
        return false;
      }
#else
      if constexpr (!std::is_nothrow_move_constructible_v<wrapped_type>) {
        return false;
      } else {
        source.emplace(std::move(*value));
      }
#endif
      return source.has_value();
    } else if constexpr (std::is_copy_constructible_v<wrapped_type>) {
#if CAORS_HAS_EXCEPTIONS
      try {
        source.emplace(*value);
      } catch (...) {
        return false;
      }
#else
      if constexpr (!std::is_nothrow_copy_constructible_v<wrapped_type>) {
        return false;
      } else {
        source.emplace(*value);
      }
#endif
      return source.has_value();
    } else {
      return false;
    }
  }
};

template <typename T> struct wrapper_traits<std::reference_wrapper<T>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = false;
  static constexpr wrapper_semantics semantics = wrapper_semantics::inline_value;
  using wrapped_type = std::remove_cv_t<T>;
};

template <typename T> struct wrapper_access<std::reference_wrapper<T>> {
  using wrapped_type = std::remove_cv_t<T>;

  [[nodiscard]] static const wrapped_type* value(const std::reference_wrapper<T>& source) noexcept {
    return std::addressof(source.get());
  }

  [[nodiscard]] static wrapped_type* mutable_value(std::reference_wrapper<T>& source) noexcept {
    return std::addressof(source.get());
  }

  [[nodiscard]] static bool has_value(const std::reference_wrapper<T>&) noexcept { return true; }
  static bool reset(std::reference_wrapper<T>&) noexcept { return false; }
  static bool ensure_value(std::reference_wrapper<T>&) { return true; }
};

} // namespace caors::meta::cap

#endif
