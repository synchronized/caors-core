// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/containers.h"

#include <catch2/catch_all.hpp>

#include <memory_resource>
#include <type_traits>

namespace {

static_assert(std::is_same_v<caors::containers::deque<int, std::allocator<int>>, std::deque<int>>);
static_assert(std::is_same_v<caors::containers::list<int, std::allocator<int>>, std::list<int>>);
static_assert(std::is_same_v<caors::containers::set<int, std::less<int>, std::allocator<int>>,
                             std::set<int>>);
static_assert(std::is_same_v<
              caors::containers::basic_string<char, std::char_traits<char>, std::allocator<char>>,
              std::string>);

TEST_CASE("关联容器将分配器传入键和值，普通复制使用固定资源", "[memory]") {
  std::pmr::monotonic_buffer_resource storage;
  using table =
      caors::containers::map<caors::containers::string,
                             caors::containers::vector<caors::containers::string>, std::less<>>;
  table source{table::allocator_type{storage}};
  const auto [it, inserted] = source.try_emplace("key");
  REQUIRE(inserted);
  it->second.emplace_back(256, 'x');
  CHECK(it->first.get_allocator().resource() == &storage);
  CHECK(it->second.get_allocator().resource() == &storage);
  CHECK(it->second.front().get_allocator().resource() == &storage);
  const table copy = source;
  CHECK(copy == source);
  CHECK(copy.begin()->first.get_allocator().resource() == &caors::memory::default_resource());
  CHECK(copy.begin()->second.front().get_allocator().resource() ==
        &caors::memory::default_resource());

  using index = caors::containers::unordered_map<int, caors::containers::string>;
  index values{index::allocator_type{storage}};
  const auto [entry, ok] = values.try_emplace(5, 128, 'v');
  REQUIRE(ok);
  CHECK(entry->second.get_allocator().resource() == &storage);
}
TEST_CASE("容器在不等价资源间赋值时保留目标分配器", "[memory]") {
  std::pmr::monotonic_buffer_resource first;
  std::pmr::monotonic_buffer_resource second;
  caors::containers::vector<caors::containers::string> source{
      caors::memory::allocator<caors::containers::string>{first}};
  source.emplace_back(256, 'x');
  const auto copy = source;
  REQUIRE(copy.size() == 1);
  CHECK(copy.front().get_allocator().resource() == &caors::memory::default_resource());

  caors::containers::vector<caors::containers::string> target{
      caors::memory::allocator<caors::containers::string>{second}};
  target = std::move(source);
  REQUIRE(target.size() == 1);
  CHECK(target.get_allocator().resource() == &second);
  CHECK(target.front().get_allocator().resource() == &second);
  CHECK(target.front() == copy.front());
}
} // namespace
