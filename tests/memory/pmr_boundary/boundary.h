// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <memory>
#include <memory_resource>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace pmr_probe {

using rows = std::pmr::vector<std::pair<std::pmr::string, std::pmr::string>>;

#if defined(_WIN32)
#if defined(CAORS_PMR_PROBE_BUILD)
#define CAORS_PMR_PROBE_API __declspec(dllexport)
#else
#define CAORS_PMR_PROBE_API __declspec(dllimport)
#endif
#else
#define CAORS_PMR_PROBE_API __attribute__((visibility("default")))
#endif
CAORS_PMR_PROBE_API rows make_rows(std::pmr::memory_resource& resource);
CAORS_PMR_PROBE_API std::pmr::memory_resource* fixed_resource() noexcept;

template <typename T> class allocator {
public:
  using value_type = T;
  using is_always_equal = std::false_type;
  allocator() noexcept : allocator(*fixed_resource()) {}
  explicit allocator(std::pmr::memory_resource& resource) noexcept : resource_(&resource) {}
  template <typename U>
  allocator(const allocator<U>& other) noexcept : resource_(other.resource()) {}

  T* allocate(std::size_t count) {
    return std::pmr::polymorphic_allocator<T>{resource_}.allocate(count);
  }
  void deallocate(T* ptr, std::size_t count) noexcept {
    std::pmr::polymorphic_allocator<T>{resource_}.deallocate(ptr, count);
  }
  template <typename U, typename... Args> void construct(U* ptr, Args&&... args) {
    std::uninitialized_construct_using_allocator(ptr, *this, std::forward<Args>(args)...);
  }
  allocator select_on_container_copy_construction() const noexcept { return {}; }
  std::pmr::memory_resource* resource() const noexcept { return resource_; }
  template <typename U> bool operator==(const allocator<U>& other) const noexcept {
    return *resource_ == *other.resource();
  }

private:
  std::pmr::memory_resource* resource_;
};

using text = std::basic_string<char, std::char_traits<char>, allocator<char>>;
using entry = std::pair<text, text>;
using allocated_rows = std::vector<entry, allocator<entry>>;
CAORS_PMR_PROBE_API allocated_rows make_allocated_rows(allocator<entry> storage = {});

} // namespace pmr_probe
