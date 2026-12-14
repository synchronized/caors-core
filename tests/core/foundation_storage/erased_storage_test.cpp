// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/core/erased_storage.h"
#include "caors/core/unique_function.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

#include <atomic>
#include <stdexcept>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#endif
#include <utility>

namespace {

using caors::erased_storage;

struct heap_only {
  explicit heap_only(int& counter) : destroyed(counter) {}
  heap_only(heap_only&&) = delete;
  ~heap_only() { ++destroyed; }
  int& destroyed;
};

TEST_CASE("擦除构造的原生布局不匹配时保留原对象") {
  erased_storage storage;
  int* original = &storage.emplace<int>(17);
  bool called = false;
  const auto init = [&](void*) {
    called = true;
    return false;
  };
  CHECK_FALSE(storage.emplace_erased(caors::storage_ops_for<char>(), init,
                                     std::type_identity<int>{}));
  CHECK_FALSE(called);
  CHECK(storage.data() == original);
  CHECK(*original == 17);
}

TEST_CASE("P04 - inline relocation changes address and heap transfer retains it") {
  caors::tracking_resource tracking;
  int destroyed = 0;
  {
    erased_storage source(tracking);
    source.emplace<int>(17);
    const void* original = source.data();
    erased_storage destination(std::move(source));
    REQUIRE(source.data() == nullptr);
    CHECK(destination.data() != original);
    CHECK(*static_cast<const int*>(destination.data()) == 17);
    CHECK(tracking.statistics().allocation_count == 0);
    destination.emplace<int>(*static_cast<const int*>(destination.data()));
    CHECK(*static_cast<const int*>(destination.data()) == 17);

    source.emplace<heap_only>(destroyed);
    const void* heap = source.data();
    erased_storage moved(std::move(source));
    CHECK(source.data() == nullptr);
    CHECK(moved.data() == heap);
    destination = std::move(moved);
    CHECK(moved.data() == nullptr);
    CHECK(destination.data() == heap);
    CHECK(tracking.statistics().allocation_count == 1);
  }
  CHECK(destroyed == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

#if CAORS_HAS_EXCEPTIONS
struct alignas(64) throwing_copy {
  explicit throwing_copy(const bool& flag) noexcept : fail(flag) {}
  throwing_copy(const throwing_copy& other) : fail(other.fail) {
    if (fail) {
      throw std::runtime_error("copy failed");
    }
  }
  const bool& fail;
};

TEST_CASE("P04 - failed emplacement preserves source and destination") {
  caors::tracking_resource tracking;
  {
    bool fail = true;
    erased_storage source(tracking);
    source.emplace<throwing_copy>(fail);
    erased_storage destination(tracking);
    destination.emplace<int>(31);
    const void* original = source.data();
    const auto before = tracking.statistics();
    REQUIRE_THROWS_AS(
        destination.emplace<throwing_copy>(*static_cast<const throwing_copy*>(original)),
        std::runtime_error);
    CHECK(source.data() == original);
    CHECK(*static_cast<const int*>(destination.data()) == 31);
    const auto after = tracking.statistics();
    CHECK(after.bytes_in_use == before.bytes_in_use);
    CHECK(after.deallocation_count == before.deallocation_count + 1);
    fail = false;
    destination.emplace<throwing_copy>(*static_cast<const throwing_copy*>(original));
    CHECK(source.data() == original);
    CHECK(destination.data() != original);
    CHECK_FALSE(static_cast<const throwing_copy*>(destination.data())->fail);
  }
  CHECK(tracking.statistics().bytes_in_use == 0);
}
#endif

} // namespace

namespace {
struct return_value {
  int operator()() const { return 1; }
};
static_assert(!std::is_constructible_v<caors::unique_function<const int&()>, return_value>);
static_assert(!std::is_copy_constructible_v<caors::unique_function<int()>>);
}

TEST_CASE("Core 回调转发引用和只移动参数，空函数指针创建空句柄", "[core]") {
  caors::unique_function<void()> empty{static_cast<void (*)()>(nullptr)};
  CHECK_FALSE(empty);
  int observed = 0;
  caors::unique_function<int&()> reference{[&]() -> int& { return observed; }};
  reference() = 42;
  CHECK(observed == 42);
  caors::unique_function<std::unique_ptr<int>(std::unique_ptr<int>)> transfer{
      [](std::unique_ptr<int> p) { return p; }};
  auto owned = std::make_unique<int>(7);
  auto* address = owned.get();
  auto moved = transfer(std::move(owned));
  CHECK(moved.get() == address);
}

TEST_CASE("拒绝擦除堆分配时保留内联旧值", "[core]") {
  caors::erased_storage storage{*std::pmr::null_memory_resource()};
  int destroyed = 0;
  const auto* original = &storage.emplace<int>(42);
  REQUIRE_THROWS_AS(storage.emplace<heap_only>(destroyed), std::bad_alloc);
  CHECK(storage.data() == original);
  CHECK(*original == 42);
  CHECK(destroyed == 0);
}

static_assert(!std::is_constructible_v<caors::unique_function<void() noexcept>, void (*)()>);
static_assert(noexcept(std::declval<caors::unique_function<void() noexcept>&>()()));

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("稳定回调的并发调用由目标同步，所有调用退出后才释放", "[core]") {
  std::atomic<int> count{};
  caors::unique_function<void() noexcept> callback{[&]() noexcept { ++count; }};
  auto run = [&] {
    for (int i = 0; i < 1000; ++i)
      callback();
  };
  {
    std::jthread worker{run};
    run();
  }
  callback.reset();
  CHECK(count.load() == 2000);
  CHECK_FALSE(callback);
}
#endif
