// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/virtual_arena.h"
#include "caors/platform.h"

#include <catch2/catch_all.hpp>
#include <cstdint>
#include <limits>
#include <vector>

#if CAORS_PLATFORM_LINUX
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

TEST_CASE("任务内的 PMR 容器共享虚拟 arena 并在释放前析构", "[memory][vm]") {
  caors::memory::virtual_arena arena;
  REQUIRE_FALSE(arena.can_allocate());
  REQUIRE(arena.release());
#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_LINUX
  const auto page = *caors::platform::page_size();
  REQUIRE(arena.reserve(5 * page));
  CHECK_FALSE(arena.reserve(page));
  {
    std::pmr::vector<int> values(&arena);
    values.assign(page / sizeof(int) + 1, 42);
    const auto used = arena.used();
    CHECK(arena.try_allocate(1, 3).error() == std::errc::invalid_argument);
    CHECK(arena.try_allocate(std::numeric_limits<std::size_t>::max()).error() ==
          std::errc::not_enough_memory);
    CHECK(arena.used() == used);
    const auto aligned = arena.try_allocate(1, 2 * page);
    REQUIRE(aligned);
    CHECK(reinterpret_cast<std::uintptr_t>(*aligned) % (2 * page) == 0);
    REQUIRE(arena.trim());
    CHECK(values.back() == 42);
  }
  REQUIRE(arena.reset());
  REQUIRE(arena.used() == 0);
  auto first = arena.try_allocate(1, 1);
  REQUIRE(first);
  *static_cast<std::byte*>(*first) = std::byte{7};
  REQUIRE(arena.trim());
  REQUIRE(arena.try_allocate(page, 1));
  CHECK(*static_cast<std::byte*>(*first) == std::byte{7});
  REQUIRE(arena.release());
  CHECK_FALSE(arena.can_allocate());
  REQUIRE(arena.reserve(page));
#else
  CHECK(arena.reserve(65536).error() == std::errc::not_supported);
#endif
}

#if CAORS_PLATFORM_LINUX
TEST_CASE("系统提交失败后虚拟 arena 保留已有容器并停止分配", "[memory][vm]") {
  caors::memory::virtual_arena arena;
  const auto page = *caors::platform::page_size();
  REQUIRE(arena.reserve(4 * page));
  {
    std::pmr::vector<std::byte> live(&arena);
    live.assign(page, std::byte{42});
    auto* original = live.data();
    REQUIRE(arena.used() == page);
    // 替换本测试独占的最后一页；跨页增加写权限时内核会拒绝该只读共享映射。
    const int fd = open("/dev/zero", O_RDONLY | O_CLOEXEC);
    REQUIRE(fd >= 0);
    auto* tail = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(original) + 3 * page);
    auto* mapped = mmap(tail, page, PROT_NONE, MAP_FIXED | MAP_SHARED, fd, 0);
    REQUIRE(close(fd) == 0);
    REQUIRE(mapped == tail);
    const auto status = arena.try_allocate(3 * page, 1);
    REQUIRE_FALSE(status);
    CHECK(status.error() == std::errc::permission_denied);
    CHECK_FALSE(arena.can_allocate());
    CHECK_FALSE(arena.try_allocate(1, 1));
    CHECK_FALSE(arena.trim());
    CHECK_FALSE(arena.reset());
    CHECK(arena.used() == page);
    CHECK(live.data() == original);
    CHECK(live.back() == std::byte{42});
    live.front() = std::byte{7};
  }
  REQUIRE(arena.release());
}
#endif
