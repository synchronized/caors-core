// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_NATIVE_TYPE_OPS_MODEL_H_
#define CAORS_META_DETAIL_NATIVE_TYPE_OPS_MODEL_H_

#include "caors/memory/resource.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/optional/traits.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/set/traits.h"
#include "caors/meta/cap/variant/traits.h"
#include "caors/meta/native_type_ops.h"

#include <memory>
#include <type_traits>
#include <utility>

namespace caors::meta::detail {

template <typename T> struct meta_copy_constructible;

template <typename T, bool = cap::sequence_traits<T>::enabled>
struct sequence_meta_copy_constructible {
  static constexpr bool value = false;
};

template <typename T> struct sequence_meta_copy_constructible<T, true> {
  static constexpr bool value =
      meta_copy_constructible<typename cap::sequence_traits<T>::element_type>::value;
};

template <typename T, bool = cap::set_traits<T>::is_set> struct set_meta_copy_constructible {
  static constexpr bool value = false;
};

template <typename T> struct set_meta_copy_constructible<T, true> {
  static constexpr bool value =
      meta_copy_constructible<typename cap::set_traits<T>::element_type>::value;
};

template <typename T, bool = cap::associative_traits<T>::is_associative>
struct associative_meta_copy_constructible {
  static constexpr bool value = false;
};

template <typename T> struct associative_meta_copy_constructible<T, true> {
  static constexpr bool value =
      meta_copy_constructible<typename cap::associative_traits<T>::key_type>::value &&
      meta_copy_constructible<typename cap::associative_traits<T>::mapped_type>::value;
};

template <typename T, bool = cap::pair_traits<T>::is_pair> struct pair_meta_copy_constructible {
  static constexpr bool value = false;
};

template <typename T> struct pair_meta_copy_constructible<T, true> {
  static constexpr bool value =
      meta_copy_constructible<typename cap::pair_traits<T>::first_type>::value &&
      meta_copy_constructible<typename cap::pair_traits<T>::second_type>::value;
};

template <typename T, bool = cap::variant_traits<T>::is_variant>
struct variant_meta_copy_constructible {
  static constexpr bool value = false;
};

template <typename T> struct variant_meta_copy_constructible<T, true> {
  static constexpr bool value = []<std::size_t... Indices>(std::index_sequence<Indices...>) {
    return (meta_copy_constructible<
                typename cap::variant_traits<T>::template alternative_type<Indices>>::value &&
            ... && true);
  }(std::make_index_sequence<cap::variant_traits<T>::size>{});
};

template <typename T> [[nodiscard]] consteval bool meta_copy_constructible_value() {
  if constexpr (!std::is_copy_constructible_v<T>) {
    return false;
  } else if constexpr (cap::sequence_traits<T>::enabled) {
    return sequence_meta_copy_constructible<T>::value;
  } else if constexpr (cap::set_traits<T>::is_set) {
    return set_meta_copy_constructible<T>::value;
  } else if constexpr (cap::associative_traits<T>::is_associative) {
    return associative_meta_copy_constructible<T>::value;
  } else if constexpr (cap::pair_traits<T>::is_pair) {
    return pair_meta_copy_constructible<T>::value;
  } else if constexpr (cap::variant_traits<T>::is_variant) {
    return variant_meta_copy_constructible<T>::value;
  } else if constexpr (cap::optional_traits<T>::enabled) {
    return meta_copy_constructible<typename cap::optional_traits<T>::element_type>::value;
  } else {
    return true;
  }
}

template <typename T> struct meta_copy_constructible {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  static constexpr bool value = meta_copy_constructible_value<type>();
};

// 标准关联容器的构造与赋值声明可能存在，但操作体仍依赖比较器或散列策略。
template <typename T, template <typename> class Property> consteval bool keyed_policy_supports() {
  if constexpr (
      requires { cap::associative_traits<T>::standard_unique_keys; } ||
      requires { cap::set_traits<T>::standard_unique_keys; }) {
    if constexpr (requires { typename T::hasher; })
      return Property<typename T::hasher>::value && Property<typename T::key_equal>::value;
    else
      return Property<typename T::key_compare>::value;
  }
  return true;
}

template <typename T> struct policy_value_initializable : std::bool_constant < requires {
  T{};
}>{};

template <typename T> consteval bool meta_default_constructible() {
  if constexpr (
      requires { cap::associative_traits<T>::standard_unique_keys; } ||
      requires { cap::set_traits<T>::standard_unique_keys; })
    return std::is_default_constructible_v<typename T::allocator_type> &&
           keyed_policy_supports<T, policy_value_initializable>() &&
           std::is_default_constructible_v<T>;
  return std::is_default_constructible_v<T>;
}

template <typename T> struct meta_copy_assignable {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;

  static constexpr bool value = [] {
    if constexpr (cap::sequence_traits<type>::enabled || cap::set_traits<type>::is_set ||
                  cap::associative_traits<type>::is_associative || cap::pair_traits<type>::is_pair ||
                  cap::variant_traits<type>::is_variant || cap::optional_traits<type>::enabled) {
      if constexpr (!meta_copy_constructible<type>::value ||
                    !keyed_policy_supports<type, std::is_copy_assignable>()) {
        return false;
      } else {
        return std::is_assignable_v<type&, const type&>;
      }
    } else {
      return std::is_assignable_v<type&, const type&>;
    }
  }();
};

template <typename T> void copy_construct_at(void* dest, const void* source, memory_resource* r) {
  const auto& value = *static_cast<const T*>(source);
  if constexpr (requires { T(value, typename T::allocator_type{r}); }) {
    if (r) {
      std::construct_at(static_cast<T*>(dest), value, typename T::allocator_type{r});
      return;
    }
  }
  std::construct_at(static_cast<T*>(dest), value);
}

template <typename T> const core::storage_ops* storage_for() noexcept {
  if constexpr (!std::is_nothrow_destructible_v<T>)
    return nullptr;
  else if constexpr (meta_copy_constructible<T>::value)
    return &core::storage_ops_for<T, &copy_construct_at<T>>();
  else
    return &core::storage_ops_for<T>();
}

// 逐元素传递目标资源。嵌套数组与构造失败时均按构造的逆序清理。
template <typename T> void construct_array_element(T* value, memory::memory_resource* resource) {
  if constexpr (std::is_bounded_array_v<T>) {
    std::size_t count = 0;
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      for (; count < std::extent_v<T>; ++count)
        construct_array_element(std::addressof((*value)[count]), resource);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      while (count > 0)
        core::detail::destroy_at_reverse(std::addressof((*value)[--count]));
      throw;
    }
#endif
  } else {
    using pmr_allocator = std::pmr::polymorphic_allocator<std::byte>;
    if constexpr (std::uses_allocator_v<T, pmr_allocator> &&
                  !std::uses_allocator_v<T, base::allocator<std::byte>>)
      std::uninitialized_construct_using_allocator(value, pmr_allocator{resource});
    else
      base::allocator<std::byte>{resource}.construct(value);
  }
}

// 旧式资源工厂返回已分配对象，释放须回到创建它的资源。
template <typename T> void* resource_default_construct_value(memory_resource* resource) {
  auto* target = resource ? resource : &base::default_resource();
  auto block = memory::allocate_block(sizeof(T), alignof(T), target);
  construct_array_element(static_cast<T*>(block.data()), target);
  return block.release();
}

template <typename T>
void resource_destroy_value(memory_resource* resource, void* object) noexcept {
  if (object) {
    core::detail::destroy_at_reverse(static_cast<T*>(object));
    (resource ? resource : &base::default_resource())->deallocate(object, sizeof(T), alignof(T));
  }
}

template <typename T> bool assign_value(void* target, const void* source) {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (meta_copy_assignable<type>::value) {
    *static_cast<type*>(target) = *static_cast<const type*>(source);
    return true;
  } else {
    return false;
  }
}

template <typename T> native_type_ops::construct_fn value_construct_fn_of() noexcept {
  if constexpr (meta_default_constructible<T>() && std::is_destructible_v<T>) {
    return [](void* dest, memory_resource* r) {
      if (r)
        construct_array_element(static_cast<T*>(dest), r);
      else
        ::new (dest) T();
    };
  } else {
    return nullptr;
  }
}

// 非传播分配器可能要求在目标资源上逐个搬迁元素。
template <typename T> consteval bool meta_move_assignable() {
  if constexpr (!std::is_move_assignable_v<T> ||
                !keyed_policy_supports<T, std::is_move_assignable>())
    return false;
  else if constexpr (requires {
                       typename T::allocator_type;
                       typename T::value_type;
                     }) {
    using alloc = std::allocator_traits<typename T::allocator_type>;
    if constexpr (!alloc::propagate_on_container_move_assignment::value &&
                  !alloc::is_always_equal::value) {
      using element = typename T::value_type;
      if constexpr (cap::sequence_traits<T>::enabled)
        return std::is_move_constructible_v<element> && meta_move_assignable<element>();
      else
        return std::is_move_constructible_v<element>;
    }
  }
  return true;
}

template <typename T>
[[nodiscard]] native_type_ops::move_assign_fn value_move_assign_fn_of() noexcept {
  if constexpr (meta_move_assignable<T>()) {
    return [](void* dest, void* source) {
      *static_cast<T*>(dest) = std::move(*static_cast<T*>(source));
      return true;
    };
  } else {
    return nullptr;
  }
}

template <typename T> [[nodiscard]] native_type_ops::assign_fn value_assign_fn_of() noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (meta_copy_assignable<type>::value) {
    return &assign_value<type>;
  } else {
    return nullptr;
  }
}

template <typename T>
[[nodiscard]] auto resource_default_construct_fn_of() noexcept -> void* (*)(memory_resource*) {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (meta_default_constructible<type>()) {
    return &resource_default_construct_value<type>;
  } else {
    return nullptr;
  }
}

template <typename T>
[[nodiscard]] auto resource_destroy_fn_of() noexcept -> void (*)(memory_resource*, void*) noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  if constexpr (std::is_nothrow_destructible_v<type>) {
    return &resource_destroy_value<type>;
  } else {
    return nullptr;
  }
}

} // namespace caors::meta::detail

#endif
