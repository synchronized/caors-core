// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/data/value.h"
#include "caors/memory/arena_resource.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/tracking.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <new>
#include <stdexcept>
#include <utility>

namespace {
class budget_probe final : public std::pmr::memory_resource {
public:
  explicit budget_probe(const caors::memory_budget& budget) : budget_(budget) {}
  std::size_t allocations{};
  std::size_t at_allocate{};
  std::size_t at_release{};
  bool fail{};

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    ++allocations;
    at_allocate = budget_.used();
    if (fail)
      return std::pmr::null_memory_resource()->allocate(bytes, alignment);
    return std::pmr::new_delete_resource()->allocate(bytes, alignment);
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    at_release = budget_.used();
    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
  const caors::memory_budget& budget_;
};
} // namespace

TEST_CASE("按容量计费，扩容与移动替换先释放原块再归还额度", "[core][memory]") {
  caors::memory_budget budget{96};
  budget_probe probe{budget};
  {
    caors::byte_buffer bytes{budget, probe};
    bytes.resize(32);
    REQUIRE(probe.at_allocate == 32);
    SECTION("自身追加计入两块峰值") {
      bytes[0] = std::byte{42};
      bytes.append(std::as_const(bytes).view());
      CHECK(std::as_const(bytes)[32] == std::byte{42});
    }
    SECTION("移动赋值不能先覆盖原凭证") {
      caors::byte_buffer next{budget, probe};
      next.reserve(64);
      bytes = std::move(next);
      CHECK(next.capacity() == 0);
    }
    CHECK(probe.at_allocate == 96);
    CHECK(probe.at_release == 96);
    CHECK(budget.used() == 64);
    bytes.clear();
    CHECK(budget.used() == 64);
  }
  CHECK(probe.at_release == 64);
  CHECK(budget.used() == 0);
}

TEST_CASE("预算预留支持无异常拒绝并在释放竞争额度后重试", "[core][memory]") {
  caors::memory_budget budget{96};
  caors::byte_buffer bytes{budget};
  bytes.resize(32);
  auto held = budget.try_reserve(1);
  CHECK(bytes.try_reserve(32));
  CHECK_FALSE(bytes.try_reserve((std::numeric_limits<std::size_t>::max)()));
  CHECK_FALSE(bytes.try_reserve(64));
  CHECK(bytes.capacity() == 32);
  CHECK(budget.used() == 33);
  held = {};
  REQUIRE(bytes.try_reserve(64));
  CHECK(bytes.size() == 32);
  CHECK(budget.used() == 64);
}

TEST_CASE("缓冲预算归还与 Arena 向上游归还内存相互独立", "[core][memory]") {
  caors::tracking_resource upstream;
  caors::arena_resource arena{256, &upstream};
  caors::memory_budget budget{32};
  {
    caors::byte_buffer bytes{budget, arena};
    bytes.reserve(32);
    CHECK(budget.used() == 32);
  }
  CHECK(budget.used() == 0);
  CHECK(upstream.statistics().bytes_in_use > 0);
  arena.release();
  CHECK(upstream.statistics().bytes_in_use == 0);
}

TEST_CASE("降额期间可直接冻结并切片，最后归还后恢复接纳", "[core][memory]") {
  caors::memory_budget budget{32};
  caors::byte_buffer bytes{budget};
  bytes.reserve(32);
  bytes.resize(4);
  budget.set_limit(8);
  CHECK_FALSE(bytes.try_reserve(64));
  caors::shared_byte_buffer last;
  {
    auto frozen = std::move(bytes).freeze();
    REQUIRE(frozen);
    last = frozen->slice(0, 1).value();
  }
  CHECK(last.view().size() == 1);
  CHECK(budget.snapshot().overcommitted);
  CHECK(budget.used() == 32);
  CHECK_FALSE(bytes.try_reserve(1));
  last = {};
  CHECK(budget.snapshot().available == 8);
  CHECK(bytes.try_reserve(8));
}

TEST_CASE("直接冻结与嵌套切片只占一份容量，空切片不保活", "[core][memory]") {
  caors::memory_budget budget{32};
  caors::shared_byte_buffer last, empty;
  {
    caors::byte_buffer bytes{budget};
    bytes.reserve(32);
    bytes.resize(4);
    const auto* address = std::as_const(bytes).data();
    auto frozen = std::move(bytes).freeze();
    REQUIRE(frozen);
    CHECK(frozen->view().data() == address);
    CHECK(bytes.capacity() == 0);
    auto tail = frozen->slice(1, 3).value();
    last = tail.slice(1, 1).value();
    empty = tail.slice(3, 0).value();
    CHECK(last.view().data() == address + 2);
    CHECK(budget.used() == 32);
  }
  CHECK(budget.used() == 32);
  last = {};
  CHECK(budget.used() == 0);
  CHECK(empty.view().data() == nullptr);
}

TEST_CASE("冻结复制按有效长度申请，额度不足保留可写别名与原块", "[core][memory]") {
  caors::memory_budget budget{40};
  caors::byte_buffer bytes{budget};
  bytes.reserve(32);
  bytes.resize(8);
  auto* alias = bytes.data();
  auto held = budget.try_reserve(1);
  auto rejected = std::move(bytes).freeze();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error() == caors::error{caors::errc::out_of_memory});
  CHECK(budget.used() == 33);
  REQUIRE(std::as_const(bytes).data() == alias);
  alias[0] = std::byte{42};
  const auto original = reinterpret_cast<std::uintptr_t>(alias);
  held = {};
  auto frozen = std::move(bytes).freeze();
  REQUIRE(frozen);
  CHECK(reinterpret_cast<std::uintptr_t>(frozen->view().data()) != original);
  CHECK(frozen->view().front() == std::byte{42});
  CHECK(budget.used() == 8);
  bytes.reserve(32);
  CHECK(budget.used() == 40);
  REQUIRE(std::move(bytes).freeze());
  CHECK(budget.used() == 8);
}

TEST_CASE("预算缓冲移动后沿用来源预算，冻结结果可活过预算对象", "[core][memory]") {
  caors::shared_byte_buffer published;
  {
    caors::memory_budget first{4}, second{12};
    caors::byte_buffer target{first}, source{second};
    target.resize(4);
    source.resize(4);
    caors::byte_buffer moved{std::move(source)};
    target = std::move(moved);
    CHECK(first.used() == 0);
    CHECK(second.used() == 4);
    target.reserve(8);
    published = std::move(target).freeze().value();
    CHECK(second.used() == 8);
  }
  CHECK(published.view().size() == 4);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("超长预留抛出长度错误且不占用预算", "[core][memory]") {
  caors::memory_budget budget{32};
  caors::byte_buffer bytes{budget};
  REQUIRE_THROWS_AS(bytes.reserve((std::numeric_limits<std::size_t>::max)()), std::length_error);
  CHECK(budget.used() == 0);
}

TEST_CASE("峰值被拒或资源分配失败均保留原容量和额度", "[core][memory]") {
  caors::memory_budget budget{96};
  budget_probe probe{budget};
  caors::byte_buffer bytes{budget, probe};
  bytes.resize(32);
  bytes[0] = std::byte{7};
  const auto* old = std::as_const(bytes).data();
  SECTION("缺一个字节，不触及底层资源") {
    auto held = budget.try_reserve(1);
    REQUIRE_THROWS_AS(bytes.reserve(64), std::bad_alloc);
    REQUIRE_THROWS_AS(bytes.resize(33), std::bad_alloc);
    REQUIRE_THROWS_AS(bytes.push_back(std::byte{1}), std::bad_alloc);
    CHECK(probe.allocations == 1);
    CHECK(budget.used() == 33);
  }
  SECTION("额度已获准，分配抛出后自动回滚") {
    probe.fail = true;
    CHECK_FALSE(bytes.try_reserve(64));
    CHECK(budget.used() == 32);
    REQUIRE_THROWS_AS(bytes.append(std::as_const(bytes).view()), std::bad_alloc);
    CHECK(probe.at_allocate == 96);
  }
  CHECK(budget.used() == 32);
  CHECK(bytes.capacity() == 32);
  CHECK(bytes.size() == 32);
  CHECK(std::as_const(bytes).data() == old);
  CHECK(std::as_const(bytes)[0] == std::byte{7});
}
#endif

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
  const auto tag = caors::register_memory_tag("test.byte_buffer.freeze");
  auto& resource = caors::resource(tag);
  REQUIRE(&resource != &caors::default_resource());
  REQUIRE(resource == caors::default_resource());
  const auto baseline = caors::statistics(tag).live_bytes;
  caors::byte_buffer source{resource};
  const std::array input{std::byte{42}};
  source.append(input);
  REQUIRE(caors::statistics(tag).live_bytes > baseline);
  auto frozen = std::move(source).freeze();
  REQUIRE(frozen);
  CHECK(caors::statistics(tag).live_bytes == baseline);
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
