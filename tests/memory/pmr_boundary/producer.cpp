// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/memory_block.h"

#include "caors/memory/heap.h"

namespace pmr_probe {

caors::memory::memory_block make_resource_block(std::pmr::memory_resource& resource) {
  return caors::memory::allocate_block(320, 128, &resource);
}

caors::result<caors::identity::string_name, std::error_code> intern_name(std::string_view text) {
  return caors::identity::string_name::try_intern(text);
}

caors::result<caors::memory::memory_tag, std::error_code> try_tag(std::string_view name) {
  return caors::memory::try_register_memory_tag(name);
}

std::string_view tag_name(caors::memory::memory_tag tag) {
  return caors::memory::memory_tag_name(tag);
}

void* make_heap_block(std::size_t bytes, caors::memory::memory_tag tag) {
  return caors::memory::heap_allocate(bytes, 128, tag);
}

caors::core::unique_function<int()> make_callback(std::pmr::memory_resource& resource,
                                                  int& destructions) {
  struct alignas(64) callback {
    explicit callback(int& counter) : destroyed(counter) {}
    callback(callback&&) = delete;
    ~callback() { ++destroyed; }
    int operator()() { return ++calls; }
    int& destroyed;
    int calls = 0;
  };
  return {resource, std::in_place_type<callback>, destructions};
}

inline_rows make_inline_rows(std::pmr::memory_resource& resource) {
  inline_rows result(resource);
  result.emplace_back("first", "inline");
  result.emplace_back("second", "overflow").second.assign(256, 'x');
  return result;
}

allocated_rows make_allocated_rows(caors::memory::allocator<entry> storage) {
  allocated_rows result{storage};
  auto& [first, second] = result.emplace_back();
  first.assign(256, 'k');
  second.assign(512, 'v');
  return result;
}

allocated_rows make_default_rows() { return make_allocated_rows({}); }

allocated_rows make_tagged_rows(std::string_view name) {
  return make_allocated_rows(caors::memory::allocator<entry>{
      caors::memory::resource(caors::memory::register_memory_tag(name))});
}

rows make_rows(std::pmr::memory_resource& resource) {
  rows result{&resource};
  result.reserve(1);
  auto& [key, value] = result.emplace_back();
  key.assign(256, 'k');
  value.assign(512, 'v');
  return result;
}

} // namespace pmr_probe
