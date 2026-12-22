// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/containers.h"

#include <catch2/catch_all.hpp>

#include <memory_resource>
#include <type_traits>

namespace {

static_assert(std::is_same_v<caors::deque<int, std::allocator<int>>, std::deque<int>>);
static_assert(std::is_same_v<caors::list<int, std::allocator<int>>, std::list<int>>);
static_assert(std::is_same_v<caors::set<int, std::less<int>, std::allocator<int>>,
                             std::set<int>>);
static_assert(std::is_same_v<
              caors::basic_string<char, std::char_traits<char>, std::allocator<char>>,
              std::string>);

TEST_CASE("关联容器将分配器传入键和值，普通复制使用固定资源", "[memory]") {
  std::pmr::monotonic_buffer_resource storage;
  using table =
      caors::map<caors::string,
                             caors::vector<caors::string>, std::less<>>;
  table source(storage);
  const auto [it, inserted] = source.try_emplace("key");
  REQUIRE(inserted);
  it->second.emplace_back(256, 'x');
  CHECK(it->first.get_allocator().resource() == &storage);
  CHECK(it->second.get_allocator().resource() == &storage);
  CHECK(it->second.front().get_allocator().resource() == &storage);
  const table copy = source;
  CHECK(copy == source);
  CHECK(copy.begin()->first.get_allocator().resource() == &caors::default_resource());
  CHECK(copy.begin()->second.front().get_allocator().resource() ==
        &caors::default_resource());

  using index = caors::unordered_map<int, caors::string>;
  index values(&storage);
  const auto [entry, ok] = values.try_emplace(5, 128, 'v');
  REQUIRE(ok);
  CHECK(entry->second.get_allocator().resource() == &storage);
}
TEST_CASE("容器在不等价资源间赋值时保留目标分配器", "[memory]") {
  std::pmr::monotonic_buffer_resource first;
  std::pmr::monotonic_buffer_resource second;
  caors::vector<caors::string> source{
      caors::allocator<caors::string>{first}};
  source.emplace_back(256, 'x');
  const auto copy = source;
  REQUIRE(copy.size() == 1);
  CHECK(copy.front().get_allocator().resource() == &caors::default_resource());

  caors::vector<caors::string> target{
      caors::allocator<caors::string>{second}};
  target = std::move(source);
  REQUIRE(target.size() == 1);
  CHECK(target.get_allocator().resource() == &second);
  CHECK(target.front().get_allocator().resource() == &second);
  CHECK(target.front() == copy.front());
}

TEST_CASE("容器直接借用资源，字节分配器可转换为元素分配器", "[memory]") {
  std::pmr::monotonic_buffer_resource pool;
  caors::memory_resource& resource = pool;
  caors::vector<int> values(100, resource);
  caors::string name("player", &pool);
  caors::small_vector<int, 2> small(&pool);
  small.resize(4);
  CHECK(values.size() == 100);
  CHECK(values.get_allocator().resource() == &pool);
  CHECK(name == "player");
  CHECK(name.get_allocator().resource() == &pool);
  CHECK(small.get_allocator().resource() == &pool);

  const auto alloc = caors::allocator{resource};
  static_assert(std::is_same_v<decltype(alloc), const caors::allocator<std::byte>>);
  caors::map<int, float> weights(alloc);
  CHECK(weights.get_allocator().resource() == &pool);
  caors::memory_resource* missing = nullptr;
  caors::string empty(missing);
  CHECK(empty.empty());
  CHECK(empty.get_allocator().resource() == &caors::default_resource());
}

TEST_CASE("资源指针作为分配器和列表元素时含义不同", "[memory]") {
  std::pmr::monotonic_buffer_resource pool;
  caors::vector<caors::memory_resource*> values(&pool);
  CHECK(values.empty());
  CHECK(values.get_allocator().resource() == &pool);
  caors::vector<caors::memory_resource*> elements{&pool};
  REQUIRE(elements.size() == 1);
  CHECK(elements.front() == &pool);
  CHECK(elements.get_allocator().resource() == &caors::default_resource());
  caors::vector<caors::memory_resource*> slots(2, caors::allocator{&pool});
  REQUIRE(slots.size() == 2);
  CHECK(slots.front() == nullptr);
  CHECK(slots.get_allocator().resource() == &pool);
}
} // namespace
