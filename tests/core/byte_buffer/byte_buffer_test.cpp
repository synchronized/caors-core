// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/value.h"
#include "caors/memory/memory_tag.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <utility>

TEST_CASE("冻结与切片共享长期字节块，自身追加允许扩容", "[core]") {
  caors::byte_buffer bytes;
  std::array input{std::byte{1}, std::byte{2}, std::byte{3}};
  bytes.append(input);
  bytes.append(std::as_const(bytes).view().first(2));
  CHECK(std::as_const(bytes)[3] == input[0]);
  const auto* address = std::as_const(bytes).data();
  auto frozen = std::move(bytes).freeze();
  REQUIRE(frozen);
  CHECK(bytes.empty());
  CHECK(frozen->view().data() == address);
  auto slice = frozen->slice(1, 2);
  REQUIRE(slice);
  CHECK(slice->view().data() == address + 1);
  CHECK_FALSE(frozen->slice(2, (std::numeric_limits<std::size_t>::max)()));
  caors::value binary{*slice};
  CHECK(binary.get_if<caors::shared_byte_buffer>()->view()[1] == input[2]);
}

TEST_CASE("暂存资源的字节通过显式复制发布", "[core]") {
  caors::shared_byte_buffer published;
  {
    std::pmr::monotonic_buffer_resource scratch;
    caors::byte_buffer bytes{scratch};
    bytes.resize(4);
    CHECK(bytes[2] == std::byte{});
    bytes[2] = std::byte{9};
    CHECK_FALSE(std::move(bytes).freeze());
    REQUIRE(bytes.size() == 4);
    published = caors::shared_byte_buffer::copy(bytes.view());
  }
  CHECK(published.view()[2] == std::byte{9});
}

TEST_CASE("已借出的可写地址随所有权移动，冻结隔离当前块", "[core]") {
  using caors::byte_buffer;
  byte_buffer source;
  source.resize(4);
  std::byte* borrowed = nullptr;
  SECTION("指针") { borrowed = source.data(); }
  SECTION("可写视图") { borrowed = source.view().data(); }
  SECTION("元素引用") { borrowed = &source[0]; }
  SECTION("迭代器") { borrowed = &*source.begin(); }
  SECTION("尾后迭代器") { borrowed = &*(source.end() - 4); }

  const auto original = reinterpret_cast<std::uintptr_t>(borrowed);
  byte_buffer moved{std::move(source)};
  byte_buffer last;
  last = std::move(moved);
  last.clear();
  last.resize(2);
  borrowed[1] = std::byte{17};
  auto frozen = std::move(last).freeze();
  REQUIRE(frozen);
  REQUIRE(frozen->view().size() == 2);
  CHECK(frozen->view()[1] == std::byte{17});
  CHECK(reinterpret_cast<std::uintptr_t>(frozen->view().data()) != original);
  CHECK(last.empty());
}

TEST_CASE("更换存储块后旧借用失效，新块可以直接冻结", "[core]") {
  caors::byte_buffer bytes;
  bytes.resize(2);
  bytes[0] = std::byte{42};
  SECTION("预留扩容") { bytes.reserve(bytes.capacity() + 1); }
  SECTION("追加扩容") { bytes.append(bytes.view()); }
  const auto* address = std::as_const(bytes).data();
  auto frozen = std::move(bytes).freeze();
  REQUIRE(frozen);
  CHECK(frozen->view().data() == address);
  CHECK(frozen->view().front() == std::byte{42});
}

TEST_CASE("发布快照后原可写输入可独立修改，切片可独立存活", "[core]") {
  std::array input{std::byte{1}, std::byte{2}};
  caors::shared_byte_buffer slice;
  {
    auto snapshot = caors::shared_byte_buffer::copy(input);
    auto part = snapshot.slice(1, 1);
    REQUIRE(part);
    slice = std::move(*part);
    input[1] = std::byte{7};
  }
  REQUIRE(slice.view().size() == 1);
  CHECK(slice.view().front() == std::byte{2});
}

TEST_CASE("空切片不保留底层地址，嵌套切片独立持有原分配", "[core][memory]") {
  const std::array input{std::byte{1}, std::byte{2}, std::byte{3}};
  auto source = caors::shared_byte_buffer::copy(input);
  const auto* original = source.view().data();
  auto end = source.slice(input.size(), 0);
  REQUIRE(end);
  CHECK(end->view().data() == nullptr);
  CHECK_FALSE(source.slice(input.size() + 1, 0));
  auto tail = source.slice(1, 2).value();
  auto last = tail.slice(1, 1).value();
  source = {};
  tail = {};
  REQUIRE(last.view().data() == original + 2);
  CHECK(last.view().front() == input.back());
}

TEST_CASE("等价标签资源冻结时复制载荷并归还原标签", "[core][memory]") {
  const auto tag = caors::memory::register_memory_tag("test.byte_buffer.freeze");
  auto& resource = caors::memory::resource(tag);
  REQUIRE(&resource != &caors::memory::default_resource());
  REQUIRE(resource == caors::memory::default_resource());
  const auto baseline = caors::memory::statistics(tag).live_bytes;
  caors::byte_buffer source{resource};
  const std::array input{std::byte{42}};
  source.append(input);
  REQUIRE(caors::memory::statistics(tag).live_bytes > baseline);
  auto frozen = std::move(source).freeze();
  REQUIRE(frozen);
  CHECK(caors::memory::statistics(tag).live_bytes == baseline);
  CHECK(frozen->view().front() == input.front());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("扩容分配失败保留已有字节和容量", "[core][memory]") {
  std::array<std::byte, 128> arena{};
  std::pmr::monotonic_buffer_resource scratch{arena.data(), arena.size(),
                                              std::pmr::null_memory_resource()};
  caors::byte_buffer source{scratch};
  const std::array input{std::byte{42}};
  source.append(input);
  const auto capacity = source.capacity();
  REQUIRE_THROWS_AS(source.reserve(2 * arena.size()), std::bad_alloc);
  CHECK(source.capacity() == capacity);
  REQUIRE(source.size() == 1);
  CHECK(std::as_const(source)[0] == input[0]);
}
#endif
