// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_STD_H_
#define CAORS_META_CAP_SEQUENCE_STD_H_

#include "caors/core/containers.h"
#include "caors/meta/cap/sequence/indexed_edit.h"
#include "caors/meta/cap/sequence/traits.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <deque>
#include <forward_list>
#include <iterator>
#include <list>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace caors::meta::cap {
namespace detail {

template <typename Container>
inline constexpr bool uses_caors_container_allocator_v =
    std::is_same_v<typename Container::allocator_type,
                   memory::allocator<typename Container::value_type>>;

template <typename T, typename = void> inline constexpr bool has_resource_allocator_v = false;

template <typename T>
inline constexpr bool has_resource_allocator_v<T, std::void_t<typename T::allocator_type>> =
    std::is_constructible_v<typename T::allocator_type, memory::memory_resource*>;

template <typename Element, typename Emplace>
[[nodiscard]] bool emplace_default_with_resource(memory::memory_resource* resource,
                                                 Emplace&& emplace) {
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if constexpr (!std::is_default_constructible_v<Element>) {
      (void)resource;
      (void)emplace;
      return false;
    } else {
      if constexpr (has_resource_allocator_v<Element> && std::is_move_constructible_v<Element>) {
        if (resource != nullptr) {
          Element value{typename Element::allocator_type{resource}};
          emplace(std::move(value));
        } else {
          emplace();
        }
      } else {
        (void)resource;
        emplace();
      }

      return true;
    }
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    return false;
  }
#endif
}

template <typename Container>
[[nodiscard]] bool resize_back_sequence(Container& values, std::size_t size,
                                        memory::memory_resource* resource) {
  using element_type = typename Container::value_type;

  if (size <= values.size()) {
    while (values.size() > size) {
      values.pop_back();
    }
    return true;
  }

  if constexpr (!std::is_default_constructible_v<element_type>) {
    (void)resource;
    return false;
  } else {
    if constexpr (!has_resource_allocator_v<element_type>) {
      (void)resource;
      values.resize(size);
      return true;
    } else {
      if (resource == nullptr) {
        values.resize(size);
        return true;
      }

      const std::size_t original_size = values.size();
      while (values.size() < size) {
        if (!emplace_default_with_resource<element_type>(resource, [&values](auto&&... args) {
              values.emplace_back(std::forward<decltype(args)>(args)...);
            })) {
          values.resize(original_size);
          return false;
        }
      }

      return true;
    }
  }
}

template <typename ForwardList> void trim_forward_list(ForwardList& values, std::size_t size) {
  auto before = values.before_begin();
  auto current = values.begin();
  std::size_t index = 0;
  while (current != values.end() && index < size) {
    ++before;
    ++current;
    ++index;
  }

  values.erase_after(before, values.end());
}

// 区间构造按输入顺序接收候选。相同的 allocator 允许完整构造后一次交换。
template <typename Container> struct owning_std_sequence {
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  template <typename Elements>
  static bool replace_elements(Container& dest, Elements sources)
    requires(std::is_move_constructible_v<typename Container::value_type> ||
             meta::detail::meta_copy_constructible<typename Container::value_type>::value)
  {
    if constexpr (std::is_move_constructible_v<typename Container::value_type>) {
      Container candidate(std::make_move_iterator(sources.begin()),
                          std::make_move_iterator(sources.end()), dest.get_allocator());
      dest.swap(candidate);
    } else {
      Container candidate(sources.begin(), sources.end(), dest.get_allocator());
      dest.swap(candidate);
    }
    return true;
  }
};

template <typename Container> struct linked_sequence : owning_std_sequence<Container> {
  template <typename Visit> static bool visit_elements(const Container& values, Visit visit) {
    for (const auto& value : values)
      if (!visit(value))
        return false;
    return true;
  }
};

template <typename Container, typename T, std::size_t N> struct fixed_sequence_edit {
private:
  using leaf_type = std::remove_all_extents_t<T>;

  // 原生数组没有整行赋值。沿静态维度安装已构造的候选，保留目标元素的生命周期和分配器。
  template <typename Element> static void install(Element& dest, Element& source) {
    if constexpr (std::is_bounded_array_v<Element>) {
      for (std::size_t i = 0; i < std::extent_v<Element>; ++i)
        install(dest[i], source[i]);
    } else if constexpr (meta::detail::meta_move_assignable<Element>()) {
      dest = std::move(source);
    } else {
      dest = std::as_const(source);
    }
  }

public:
  template <typename Elements>
  static bool replace_elements(Container& dest, Elements sources)
    requires(!std::is_const_v<leaf_type> && (meta::detail::meta_move_assignable<leaf_type>() ||
                                             meta::detail::meta_copy_assignable<leaf_type>::value))
  {
    if (sources.size() != N)
      return false;
    for (std::size_t i = 0; i < N; ++i)
      install(dest[i], sources[i]);
    return true;
  }
  static bool move(Container& values, std::size_t from, std::size_t to)
    requires requires(std::span<T, N> view) {
      detail::indexed_reorder<decltype(view)>::move(view, from, to);
    }
  {
    std::span<T, N> view{values};
    return detail::indexed_reorder<decltype(view)>::move(view, from, to);
  }
};
} // namespace detail

/** @brief `std::vector` / `caors::vector` 的顺序容器反射适配。 */
template <typename T, typename Allocator>
struct sequence_traits<std::vector<T, Allocator>>
    : detail::indexed_edit<std::vector<T, Allocator>>,
      detail::owning_std_sequence<std::vector<T, Allocator>> {
  using value_type = std::vector<T, Allocator>;
  static constexpr bool enabled = true;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    if constexpr (std::is_same_v<Allocator, allocator<T>>) {
      return "caors.vector";
    } else {
      return "std.vector";
    }
  }

  [[nodiscard]] static std::size_t size(const std::vector<T, Allocator>& values) noexcept {
    return values.size();
  }

  [[nodiscard]] static const element_type* element(const std::vector<T, Allocator>& values,
                                                   std::size_t index) noexcept
    requires(!std::same_as<T, bool>)
  {
    return index < values.size() ? std::addressof(values[index]) : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(std::vector<T, Allocator>& values,
                                                     std::size_t index) noexcept
    requires(!std::same_as<T, bool>)
  {
    return index < values.size() ? std::addressof(values[index]) : nullptr;
  }

  [[nodiscard]] static bool read_proxy(const value_type& values, std::size_t i) noexcept
    requires std::same_as<T, bool>
  {
    return values[i];
  }
  static bool write_proxy(value_type& values, std::size_t i, bool bit) noexcept
    requires std::same_as<T, bool>
  {
    values[i] = bit;
    return true;
  }

  static void clear(std::vector<T, Allocator>& values) { values.clear(); }

  [[nodiscard]] static bool resize(std::vector<T, Allocator>& values, std::size_t size) {
    if constexpr (std::is_default_constructible_v<T>) {
      values.resize(size);
      return true;
    } else {
      return false;
    }
  }

  [[nodiscard]] static bool resize(std::vector<T, Allocator>& values, std::size_t size,
                                   memory::memory_resource* resource) {
    return detail::resize_back_sequence(values, size, resource);
  }

  [[nodiscard]] static bool append(std::vector<T, Allocator>& values, const element_type& value) {
    if constexpr (meta::detail::meta_copy_constructible<T>::value) {
      values.push_back(value);
      return true;
    } else {
      return false;
    }
  }
};

/** @brief `std::array` 的固定长度顺序容器反射适配。 */
template <typename T, std::size_t Size>
struct sequence_traits<std::array<T, Size>>
    : detail::fixed_sequence_edit<std::array<T, Size>, T, Size> {
  using value_type = std::array<T, Size>;
  static constexpr bool enabled = true;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;

  static constexpr std::size_t fixed_size = Size;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "std.array";
  }

  [[nodiscard]] static constexpr std::size_t size(const std::array<T, Size>&) noexcept {
    return Size;
  }

  [[nodiscard]] static const element_type* element(const std::array<T, Size>& values,
                                                   std::size_t index) noexcept {
    return index < Size ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(std::array<T, Size>& values,
                                                     std::size_t index) noexcept {
    if constexpr (std::is_const_v<T>)
      return nullptr;
    else
      return index < Size ? &values[index] : nullptr;
  }

  static void clear(std::array<T, Size>&) noexcept {}

  [[nodiscard]] static constexpr bool resize(std::array<T, Size>&, std::size_t size) noexcept {
    return size == Size;
  }

  [[nodiscard]] static constexpr bool append(std::array<T, Size>&, const element_type&) noexcept {
    return false;
  }
};

/** @brief 原生定长数组按元素借用，保留每一维的长度。 */
template <typename T, std::size_t N>
struct sequence_traits<T[N]> : detail::fixed_sequence_edit<T[N], T, N> {
  using value_type = T[N];
  using element_type = std::remove_cv_t<T>;
  static constexpr bool enabled = true;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static constexpr std::size_t fixed_size = N;

  static constexpr std::string_view type_name_prefix() noexcept { return "c.array"; }
  static constexpr std::size_t size(const value_type&) noexcept { return N; }
  static const element_type* element(const value_type& values, std::size_t i) noexcept {
    return i < N ? &values[i] : nullptr;
  }
  static element_type* mutable_element(value_type& values, std::size_t i) noexcept
    requires(!std::is_const_v<T>)
  {
    return i < N ? &values[i] : nullptr;
  }

  static void clear(value_type&) noexcept {}
  static bool resize(value_type&, std::size_t n) noexcept { return n == N; }
};

/** @brief `std::span` 的借用顺序容器反射适配。 */
template <typename T>
struct sequence_traits<std::span<T, std::dynamic_extent>>
    : detail::indexed_reorder<std::span<T, std::dynamic_extent>> {
  using value_type = std::span<T, std::dynamic_extent>;
  static constexpr bool enabled = true;
  static constexpr bool can_read = !std::is_const_v<T>;
  static constexpr bool read_in_place = true;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.span"; }

  [[nodiscard]] static std::size_t size(const std::span<T, std::dynamic_extent>& values) noexcept {
    return values.size();
  }

  [[nodiscard]] static const element_type* element(const std::span<T, std::dynamic_extent>& values,
                                                   std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(std::span<T, std::dynamic_extent>& values,
                                                     std::size_t index) noexcept {
    if constexpr (std::is_const_v<T>) {
      (void)values;
      (void)index;
      return nullptr;
    } else {
      return index < values.size() ? &values[index] : nullptr;
    }
  }

  static void clear(std::span<T, std::dynamic_extent>&) noexcept {}

  [[nodiscard]] static bool resize(std::span<T, std::dynamic_extent>& values,
                                   std::size_t size) noexcept {
    return values.size() == size;
  }

  [[nodiscard]] static constexpr bool append(std::span<T, std::dynamic_extent>&,
                                             const element_type&) noexcept {
    return false;
  }
};

/** @brief 固定长度 `std::span` 的借用顺序容器反射适配。 */
template <typename T, std::size_t Extent>
struct sequence_traits<std::span<T, Extent>> : detail::indexed_reorder<std::span<T, Extent>> {
  using value_type = std::span<T, Extent>;
  static constexpr bool enabled = true;
  static constexpr bool can_read = !std::is_const_v<T>;
  static constexpr bool read_in_place = true;
  static constexpr std::size_t fixed_size = Extent;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.span"; }

  [[nodiscard]] static constexpr std::size_t size(const std::span<T, Extent>&) noexcept {
    return Extent;
  }

  [[nodiscard]] static const element_type* element(const std::span<T, Extent>& values,
                                                   std::size_t index) noexcept {
    return index < Extent ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(std::span<T, Extent>& values,
                                                     std::size_t index) noexcept {
    if constexpr (std::is_const_v<T>) {
      (void)values;
      (void)index;
      return nullptr;
    } else {
      return index < Extent ? &values[index] : nullptr;
    }
  }

  static void clear(std::span<T, Extent>&) noexcept {}

  [[nodiscard]] static constexpr bool resize(std::span<T, Extent>&, std::size_t size) noexcept {
    return size == Extent;
  }

  [[nodiscard]] static constexpr bool append(std::span<T, Extent>&, const element_type&) noexcept {
    return false;
  }
};

/** @brief `std::deque` 的顺序容器反射适配。 */
template <typename T, typename Allocator>
struct sequence_traits<std::deque<T, Allocator>>
    : detail::indexed_edit<std::deque<T, Allocator>>,
      detail::owning_std_sequence<std::deque<T, Allocator>> {
  using value_type = std::deque<T, Allocator>;
  static constexpr bool enabled = true;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "std.deque";
  }

  [[nodiscard]] static std::size_t size(const std::deque<T, Allocator>& values) noexcept {
    return values.size();
  }

  [[nodiscard]] static const element_type* element(const std::deque<T, Allocator>& values,
                                                   std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(std::deque<T, Allocator>& values,
                                                     std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  static void clear(std::deque<T, Allocator>& values) { values.clear(); }

  [[nodiscard]] static bool resize(std::deque<T, Allocator>& values, std::size_t size) {
    if constexpr (std::is_default_constructible_v<T>) {
      values.resize(size);
      return true;
    } else {
      return false;
    }
  }

  [[nodiscard]] static bool resize(std::deque<T, Allocator>& values, std::size_t size,
                                   memory::memory_resource* resource) {
    return detail::resize_back_sequence(values, size, resource);
  }

  [[nodiscard]] static bool append(std::deque<T, Allocator>& values, const element_type& value) {
    if constexpr (meta::detail::meta_copy_constructible<T>::value) {
      values.push_back(value);
      return true;
    } else {
      return false;
    }
  }
};

/** @brief `std::list` / `caors::list` 的顺序容器反射适配。 */
template <typename T, typename Allocator>
struct sequence_traits<std::list<T, Allocator>> : detail::linked_sequence<std::list<T, Allocator>> {
  using value_type = std::list<T, Allocator>;
  static constexpr bool enabled = true;
  using element_type = std::remove_cv_t<T>;
  using list_type = std::list<T, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    if constexpr (std::is_same_v<Allocator, allocator<T>>) {
      return "caors.list";
    } else {
      return "std.list";
    }
  }

  [[nodiscard]] static std::size_t size(const list_type& values) noexcept { return values.size(); }

  [[nodiscard]] static const element_type* element(const list_type& values,
                                                   std::size_t index) noexcept {
    if (index >= values.size()) {
      return nullptr;
    }

    auto iterator = values.begin();
    std::advance(iterator, static_cast<typename list_type::difference_type>(index));
    return &*iterator;
  }

  [[nodiscard]] static element_type* mutable_element(list_type& values,
                                                     std::size_t index) noexcept {
    if (index >= values.size()) {
      return nullptr;
    }

    auto iterator = values.begin();
    std::advance(iterator, static_cast<typename list_type::difference_type>(index));
    return &*iterator;
  }

  static bool insert(list_type& values, std::size_t i, element_type& value)
    requires(std::is_move_constructible_v<T> || meta::detail::meta_copy_constructible<T>::value)
  {
    auto at = std::next(values.begin(), static_cast<typename list_type::difference_type>(i));
    if constexpr (std::is_move_constructible_v<T>)
      values.emplace(at, std::move(value));
    else
      values.emplace(at, std::as_const(value));
    return true;
  }
  static bool erase(list_type& values, std::size_t i) {
    values.erase(std::next(values.begin(), static_cast<typename list_type::difference_type>(i)));
    return true;
  }
  static bool move(list_type& values, std::size_t from, std::size_t to) {
    auto source = std::next(values.begin(), static_cast<typename list_type::difference_type>(from));
    auto before = std::next(values.begin(),
                            static_cast<typename list_type::difference_type>(to + (from < to)));
    values.splice(before, values, source);
    return true;
  }
  static void clear(list_type& values) { values.clear(); }

  [[nodiscard]] static bool resize(list_type& values, std::size_t size) {
    if constexpr (std::is_default_constructible_v<T>) {
      values.resize(size);
      return true;
    } else {
      return false;
    }
  }

  [[nodiscard]] static bool resize(list_type& values, std::size_t size,
                                   memory::memory_resource* resource) {
    return detail::resize_back_sequence(values, size, resource);
  }

  [[nodiscard]] static bool append(list_type& values, const element_type& value) {
    if constexpr (meta::detail::meta_copy_constructible<T>::value) {
      values.push_back(value);
      return true;
    } else {
      return false;
    }
  }
};

/** @brief `std::forward_list` 的顺序容器反射适配。 */
template <typename T, typename Allocator>
struct sequence_traits<std::forward_list<T, Allocator>>
    : detail::linked_sequence<std::forward_list<T, Allocator>> {
  using value_type = std::forward_list<T, Allocator>;
  static constexpr bool enabled = true;
  using element_type = std::remove_cv_t<T>;
  using list_type = std::forward_list<T, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "std.forward_list";
  }

  [[nodiscard]] static std::size_t size(const list_type& values) noexcept {
    return static_cast<std::size_t>(std::distance(values.begin(), values.end()));
  }

  [[nodiscard]] static const element_type* element(const list_type& values,
                                                   std::size_t index) noexcept {
    auto iterator = values.begin();
    for (std::size_t current = 0; current < index && iterator != values.end(); ++current) {
      ++iterator;
    }

    return iterator != values.end() ? &*iterator : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(list_type& values,
                                                     std::size_t index) noexcept {
    auto iterator = values.begin();
    for (std::size_t current = 0; current < index && iterator != values.end(); ++current) {
      ++iterator;
    }

    return iterator != values.end() ? &*iterator : nullptr;
  }

  static bool insert(list_type& values, std::size_t i, element_type& value)
    requires(std::is_move_constructible_v<T> || meta::detail::meta_copy_constructible<T>::value)
  {
    auto at = std::next(values.before_begin(), static_cast<typename list_type::difference_type>(i));
    if constexpr (std::is_move_constructible_v<T>)
      values.emplace_after(at, std::move(value));
    else
      values.emplace_after(at, std::as_const(value));
    return true;
  }
  static bool erase(list_type& values, std::size_t i) {
    values.erase_after(
        std::next(values.before_begin(), static_cast<typename list_type::difference_type>(i)));
    return true;
  }
  static bool move(list_type& values, std::size_t from, std::size_t to) {
    auto source_before =
        std::next(values.before_begin(), static_cast<typename list_type::difference_type>(from));
    auto dest_before = std::next(
        values.before_begin(), static_cast<typename list_type::difference_type>(to + (from < to)));
    values.splice_after(dest_before, values, source_before);
    return true;
  }
  static void clear(list_type& values) { values.clear(); }

  [[nodiscard]] static bool resize(list_type& values, std::size_t size) {
    if constexpr (std::is_default_constructible_v<T>) {
      values.resize(size);
      return true;
    } else {
      return false;
    }
  }

  [[nodiscard]] static bool resize(list_type& values, std::size_t size,
                                   memory::memory_resource* resource) {
    const std::size_t current_size = sequence_traits<list_type>::size(values);
    if (size <= current_size) {
      detail::trim_forward_list(values, size);
      return true;
    }

    if constexpr (!std::is_default_constructible_v<T>) {
      (void)resource;
      return false;
    } else {
      if constexpr (!detail::has_resource_allocator_v<element_type>) {
        (void)resource;
        values.resize(size);
        return true;
      } else {
        if (resource == nullptr) {
          values.resize(size);
          return true;
        }

        auto before_end = values.before_begin();
        for (auto current = values.begin(); current != values.end(); ++current) {
          ++before_end;
        }

        std::size_t appended = current_size;
        while (appended < size) {
          if (!detail::emplace_default_with_resource<element_type>(
                  resource, [&values, &before_end](auto&&... args) {
                    before_end =
                        values.emplace_after(before_end, std::forward<decltype(args)>(args)...);
                  })) {
            detail::trim_forward_list(values, current_size);
            return false;
          }
          ++appended;
        }

        return true;
      }
    }
  }

  [[nodiscard]] static bool append(list_type& values, const element_type& value) {
    if constexpr (meta::detail::meta_copy_constructible<T>::value) {
      auto before_end = values.before_begin();
      for (auto current = values.begin(); current != values.end(); ++current) {
        ++before_end;
      }

      values.insert_after(before_end, value);
      return true;
    } else {
      return false;
    }
  }
};

} // namespace caors::meta::cap

#endif
