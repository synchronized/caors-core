// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_WRAPPER_STORAGE_MODEL_H_
#define CAORS_META_DETAIL_WRAPPER_STORAGE_MODEL_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/optional/std.h"
#include "caors/meta/cap/wrapper/traits.h"
#include "caors/meta/detail/type_view.h"
#include "caors/meta/detail/wrapper_storage.h"

#include <type_traits>
#include <typeinfo>

namespace caors::meta::detail {

template <typename T> const std::type_info* wrapper_derived_type(const T* value) noexcept {
  if constexpr (std::is_polymorphic_v<T>) {
    if (value && typeid(*value) != typeid(T))
      return &typeid(*value);
  }
  return nullptr;
}

template <typename T> struct raw_pointer_ops_model {
  using value_type = T;
  using non_cv_value_type = std::remove_cv_t<value_type>;

  [[nodiscard]] static const void* value(const void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return *static_cast<value_type* const*>(storage);
  }

  [[nodiscard]] static void* mutable_value(void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    if constexpr (std::is_const_v<value_type>) {
      return nullptr;
    } else {
      return *static_cast<value_type**>(storage);
    }
  }

  [[nodiscard]] static bool has_value(const void* storage) noexcept {
    return value(storage) != nullptr;
  }

  [[nodiscard]] static const std::type_info* dynamic_type(const void* storage) noexcept {
    return wrapper_derived_type(static_cast<const non_cv_value_type*>(value(storage)));
  }

  [[nodiscard]] static const void* dynamic_value(const void* storage) noexcept {
    const value_type* object = static_cast<const value_type*>(value(storage));
    if (object == nullptr) {
      return nullptr;
    }

    if constexpr (std::is_polymorphic_v<non_cv_value_type>) {
      return dynamic_cast<const void*>(object);
    } else {
      return object;
    }
  }

  [[nodiscard]] static void* mutable_dynamic_value(void* storage) noexcept {
    if constexpr (std::is_const_v<value_type>) {
      return nullptr;
    } else {
      value_type* object = static_cast<value_type*>(mutable_value(storage));
      if (object == nullptr) {
        return nullptr;
      }

      if constexpr (std::is_polymorphic_v<non_cv_value_type>) {
        return dynamic_cast<void*>(object);
      } else {
        return object;
      }
    }
  }

  static bool reset(void* storage) noexcept {
    if (storage == nullptr) {
      return false;
    }

    *static_cast<value_type**>(storage) = nullptr;
    return true;
  }

  static bool ensure_value(void*, memory::memory_resource*) { return false; }

  inline static const wrapper_storage value_ops{
      &value,     &mutable_value, &dynamic_type, &dynamic_value, &mutable_dynamic_value,
      &has_value, &reset,         &ensure_value, nullptr,        nullptr,
      nullptr,
  };
};

template <typename Wrapper> struct wrapper_ops_model {
  using type = std::remove_cv_t<std::remove_reference_t<Wrapper>>;
  using value_type = std::remove_cv_t<typename cap::wrapper_traits<type>::wrapped_type>;

  [[nodiscard]] static const void* value(const void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::wrapper_access<type>::value(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static void* mutable_value(void* storage) noexcept {
    if (storage == nullptr) {
      return nullptr;
    }

    return cap::wrapper_access<type>::mutable_value(*static_cast<type*>(storage));
  }

  [[nodiscard]] static bool has_value(const void* storage) noexcept {
    if (storage == nullptr) {
      return false;
    }

    return cap::wrapper_access<type>::has_value(*static_cast<const type*>(storage));
  }

  [[nodiscard]] static const std::type_info* dynamic_type(const void* storage) noexcept {
    return wrapper_derived_type(static_cast<const value_type*>(value(storage)));
  }

  [[nodiscard]] static const void* dynamic_value(const void* storage) noexcept {
    const auto* object = static_cast<const value_type*>(value(storage));
    if (object == nullptr) {
      return nullptr;
    }

    if constexpr (std::is_polymorphic_v<value_type>) {
      return dynamic_cast<const void*>(object);
    } else {
      return object;
    }
  }

  [[nodiscard]] static void* mutable_dynamic_value(void* storage) noexcept {
    auto* object = static_cast<value_type*>(mutable_value(storage));
    if (object == nullptr) {
      return nullptr;
    }

    if constexpr (std::is_polymorphic_v<value_type>) {
      return dynamic_cast<void*>(object);
    } else {
      return object;
    }
  }

  static bool reset(void* storage) noexcept {
    if (storage == nullptr) {
      return false;
    }

    return cap::wrapper_access<type>::reset(*static_cast<type*>(storage));
  }

  static bool ensure_value(void* storage, memory::memory_resource* resource) {
    if (storage == nullptr) {
      return false;
    }

    if constexpr (requires(type& source, memory::memory_resource* value_resource) {
                    cap::wrapper_access<type>::ensure_value(source, value_resource);
                  }) {
      return cap::wrapper_access<type>::ensure_value(*static_cast<type*>(storage), resource);
    } else if constexpr (requires(type& source) {
                           cap::wrapper_access<type>::ensure_value(source);
                         }) {
      return cap::wrapper_access<type>::ensure_value(*static_cast<type*>(storage));
    } else {
      return false;
    }
  }

  static bool set_value(void* storage, void* object) noexcept {
    if (storage == nullptr || object == nullptr) {
      return false;
    }

    if constexpr (requires(type& source, value_type* stored) {
                    cap::wrapper_access<type>::set_value(source, stored);
                  }) {
      return cap::wrapper_access<type>::set_value(*static_cast<type*>(storage),
                                                  static_cast<value_type*>(object));
    } else {
      return false;
    }
  }

  static bool emplace_value(void* storage, void* object) {
    if (storage == nullptr || object == nullptr) {
      return false;
    }

    if constexpr (requires(type& source, value_type* stored) {
                    cap::wrapper_access<type>::emplace_value(source, stored);
                  }) {
      return cap::wrapper_access<type>::emplace_value(*static_cast<type*>(storage),
                                                      static_cast<value_type*>(object));
    } else {
      return false;
    }
  }

  static bool set_value_with_context(void* storage, void* object,
                                     const cap::wrapper_set_context& context) noexcept {
    if (storage == nullptr || object == nullptr) {
      return false;
    }

    if constexpr (requires(type& source, value_type* stored,
                           const cap::wrapper_set_context& set_context) {
                    cap::wrapper_access<type>::set_value(source, stored, set_context);
                  }) {
      return cap::wrapper_access<type>::set_value(*static_cast<type*>(storage),
                                                  static_cast<value_type*>(object), context);
    } else {
      return false;
    }
  }

  [[nodiscard]] static wrapper_storage make() {
    wrapper_storage result{};
    if constexpr (cap::wrapper_traits<type>::semantics != cap::wrapper_semantics::unsupported) {
      result.value = &value;
      result.mutable_value = &mutable_value;
      result.dynamic_type = &dynamic_type;
      result.dynamic_value = &dynamic_value;
      result.mutable_dynamic_value = &mutable_dynamic_value;
      result.has_value = &has_value;
      result.reset = &reset;
      result.ensure_value = &ensure_value;
      if constexpr (requires(type& source, value_type* stored) {
                      cap::wrapper_access<type>::emplace_value(source, stored);
                    }) {
        result.emplace_value = &emplace_value;
      }
      result.set_value = &set_value;
      if constexpr (requires(type& source, value_type* stored,
                             const cap::wrapper_set_context& context) {
                      cap::wrapper_access<type>::set_value(source, stored, context);
                    })
        result.set_value_with_context = &set_value_with_context;
    }

    return result;
  }

  inline static const wrapper_storage value_ops = make();
};

template <typename T> [[nodiscard]] const wrapper_storage* wrapper_storage_of() {
  if constexpr (std::is_pointer_v<T>) {
    return &raw_pointer_ops_model<std::remove_pointer_t<T>>::value_ops;
  } else if constexpr (cap::wrapper_traits<T>::is_wrapper && !cap::optional_traits<T>::enabled) {
    const auto& storage = wrapper_ops_model<T>::value_ops;
    return storage.valid() ? &storage : nullptr;
  } else {
    return nullptr;
  }
}

} // namespace caors::meta::detail

#endif
