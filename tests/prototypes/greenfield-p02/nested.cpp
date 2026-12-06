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
#ifdef CAORS_P02_PMR_CONVERSION
constexpr bool propagate = true;
#else
constexpr bool propagate = false;
#endif
static_assert(std::uses_allocator_v<std::pmr::string, mixed::allocator_type> == propagate);
static_assert(std::uses_allocator_v<string, vector<string>::allocator_type>);
static_assert(
    std::uses_allocator_v<std::pmr::string, std::pmr::vector<std::pmr::string>::allocator_type>);

// 旧写法显式传资源时，标准字符串只接受一个分配器。自动传播后不能再追加第二个。
static_assert(
    std::is_constructible_v<std::pmr::string, std::size_t, char, std::pmr::memory_resource*>);
static_assert(!std::is_constructible_v<std::pmr::string, std::size_t, char,
                                       std::pmr::memory_resource*, mixed::allocator_type>);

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
  const auto* expected = propagate ? &a : &fallback;
  const bool used_fallback = fallback.allocations > before;
  if (source.front().get_allocator().resource() != expected ||
      used_fallback != (expected == &fallback))
    return false;

  // 显式指定目标容器资源复制，以及从 A 跨资源移动到 B。
  mixed copy(source, mixed::allocator_type{b});
  if (copy.front() != source.front() ||
      copy.front().get_allocator().resource() != (propagate ? &b : &fallback))
    return false;
  mixed explicit_source{mixed::allocator_type{a}};
#ifdef CAORS_P02_PMR_CONVERSION
  explicit_source.emplace_back(256, 'm');
#else
  explicit_source.emplace_back(256, 'm', &a);
#endif
  if (explicit_source.front().get_allocator().resource() != &a)
    return false;
  const auto original_chars = reinterpret_cast<std::uintptr_t>(explicit_source.front().data());
  mixed moved(std::move(explicit_source), mixed::allocator_type{b});
  const bool retained = reinterpret_cast<std::uintptr_t>(moved.front().data()) == original_chars;
  std::printf("mixed_propagation=%d retained_source_buffer=%d\n", propagate, retained);
  return moved.front().size() == 256 && moved.front().front() == 'm' &&
         moved.get_allocator().resource() == &b &&
         moved.front().get_allocator().resource() == (propagate ? &b : &a) && retained != propagate;
}
} // namespace

int main() {
  observed_resource a, b, fallback;
  restore_default restore{std::pmr::set_default_resource(&fallback)};
  const bool ok = compare(a, b, fallback);
  return ok && !a.live && !b.live && !fallback.live ? 0 : 1;
}
