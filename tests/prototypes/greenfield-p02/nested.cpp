// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/string.h"
#include "caors/base/vector.h"

#include <cstdint>
#include <cstdio>
#include <memory_resource>
#include <type_traits>
#include <utility>

namespace {
using namespace caors::base;
using mixed = vector<std::pmr::string>;
static_assert(!std::uses_allocator_v<std::pmr::string, mixed::allocator_type>);

class observed_resource final : public std::pmr::memory_resource {
public:
  unsigned allocations = 0;
  std::size_t live = 0;

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    void* block = std::pmr::new_delete_resource()->allocate(bytes, alignment);
    live += bytes;
    ++allocations;
    return block;
  }
  void do_deallocate(void* block, std::size_t bytes, std::size_t alignment) override {
    live -= bytes;
    std::pmr::new_delete_resource()->deallocate(block, bytes, alignment);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

struct restore_default {
  std::pmr::memory_resource* old;
  ~restore_default() { std::pmr::set_default_resource(old); }
};

bool compare(observed_resource& a, observed_resource& b, observed_resource& fallback) {
  vector<string> homogeneous{allocator<string>{a}};
  homogeneous.emplace_back(256, 'c');
  std::pmr::vector<std::pmr::string> standard{&a};
  standard.emplace_back(256, 's');
  if (homogeneous.front().get_allocator().resource() != &a ||
      standard.front().get_allocator().resource() != &a)
    return false;

  mixed source{mixed::allocator_type{a}};
  const auto before = fallback.allocations;
  source.emplace_back(256, 'x');
  const auto* expected = &fallback;
  const bool used_fallback = fallback.allocations > before;
  if (source.front().get_allocator().resource() != expected || !used_fallback)
    return false;

  // 显式指定目标容器资源复制，以及从 A 跨资源移动到 B。
  mixed copy(source, mixed::allocator_type{b});
  if (copy.front() != source.front() || copy.front().get_allocator().resource() != &fallback)
    return false;
  mixed explicit_source{mixed::allocator_type{a}};
  explicit_source.emplace_back(256, 'm', &a);
  if (explicit_source.front().get_allocator().resource() != &a)
    return false;
  const auto original_chars = reinterpret_cast<std::uintptr_t>(explicit_source.front().data());
  mixed moved(std::move(explicit_source), mixed::allocator_type{b});
  const bool retained = reinterpret_cast<std::uintptr_t>(moved.front().data()) == original_chars;
  std::printf("retained_source_buffer=%d\n", retained);
  return moved.front().size() == 256 && moved.front().front() == 'm' &&
         moved.get_allocator().resource() == &b && moved.front().get_allocator().resource() == &a &&
         retained;
}
} // namespace

int main() {
  observed_resource a, b, fallback;
  restore_default restore{std::pmr::set_default_resource(&fallback)};
  const bool ok = compare(a, b, fallback);
  return ok && !a.live && !b.live && !fallback.live ? 0 : 1;
}
