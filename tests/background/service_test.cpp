// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/background/module_service.h"
#include "caors/base/config.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/platform/detection.h"
#include <catch2/catch_all.hpp>
#include <cstdlib>
#include <limits>
#include <thread>

namespace {
namespace bg = caors::background;
using caors::byte_buffer;
using caors::executor_ref;
namespace module_checks {
inline constexpr bg::operation_spec first{"first", 64, 16};
inline constexpr bg::operation_spec second{"second", 64, 16};
inline constexpr bg::operation_spec foreign{"first", 64, 16};
inline constexpr bg::owned_operation_spec owned_first{"first", 64, 16};
using declared_ops = bg::compute_module<"test", first, second>;
using swapped_ops = bg::compute_module<"test", second, first>;
using other_ops = bg::compute_module<"other", first, second>;
using owned_ops = bg::compute_module<"test", owned_first, second>;
static_assert(declared_ops::key<first>().id == 1 && declared_ops::key<second>().id == 2);
static_assert(!declared_ops::contains<foreign>);
static_assert(!std::is_default_constructible_v<declared_ops::bindings>);
static_assert(!std::is_convertible_v<swapped_ops::bindings, declared_ops::bindings>);
static_assert(!std::is_convertible_v<other_ops::bindings, declared_ops::bindings>);
static_assert(!std::is_convertible_v<owned_ops::bindings, declared_ops::bindings>);
#if !CAORS_PLATFORM_WEB
// 使用真实绑定取出清单，覆盖同容量操作换序、改名和更换输出模式。
constexpr auto fill =
    [](std::span<const std::byte>,
       std::span<std::byte>) noexcept -> caors::result<std::size_t, std::uint32_t> { return 0; };
constexpr auto produce_empty = [](std::span<const std::byte>, std::size_t) noexcept
    -> caors::result<bg::owned_bytes, std::uint32_t> { return bg::owned_bytes::adopt({}, 0, 0); };
template <class Ops, const auto& Item = first, const auto& Fn = fill> struct fixture : Ops {
  inline static constexpr auto implementations =
      Ops::implement(Ops::template bind<Item>(Fn), Ops::template bind<second>(fill));
};
constexpr auto manifest = bg::describe_module<fixture<declared_ops>>().manifest;
static_assert(manifest != bg::describe_module<fixture<swapped_ops>>().manifest);
static_assert(manifest != bg::describe_module<fixture<other_ops>>().manifest);
static_assert(manifest !=
              bg::describe_module<fixture<owned_ops, owned_first, produce_empty>>().manifest);
#endif
} // namespace module_checks
constexpr bg::operation_id key{1};
caors::result<std::size_t, std::uint32_t> compute(std::span<const std::byte> in,
                                                  std::span<std::byte> out) noexcept {
  if (in.front() == std::byte{2})
    return caors::unexpected{42u};
  if (in.front() == std::byte{3})
    return out.size() + 1;
  out.front() = in.front();
  return 1;
}
constexpr bg::operation ops[]{{key, 64, 16, compute}};
byte_buffer input(unsigned char n = 1) {
  byte_buffer b;
  b.reserve(1);
  b.push_back(std::byte{n});
  return b;
}

void execute(caors::manual_executor& queue) {
  std::size_t n{};
  std::thread worker([&] { n = queue.poll(); });
  worker.join();
  REQUIRE(n == 1);
}

TEST_CASE("空闲即投递，推进时接续等待项，领取结果前保留完成名额", "[background]") {
  caors::manual_executor queue{1};
  bg::service s{executor_ref{queue}, ops, 64};
  auto a = input(), b = input(2), c = input(3);
  auto x = s.try_submit(key, a, {4, 2});
  auto y = s.try_submit(key, b, {4});
  REQUIRE(x);
  REQUIRE(y);
  REQUIRE(a.empty());
  execute(queue);
  CHECK_FALSE(s.try_receive());
  REQUIRE(s.poll() == 1);
  execute(queue);
  REQUIRE(s.poll() == 1);
  auto full = s.try_submit(key, c, {4});
  REQUIRE_FALSE(full);
  CHECK(full.error() == bg::submit_error::full);
  auto first = s.try_receive();
  REQUIRE(first);
  CHECK(first->id == *x);
  REQUIRE(first->value);
  CHECK(first->value->view().size() == 1);
  CHECK(first->value->view()[0] == std::byte{1});
  CHECK(s.held() == 4);
  auto next = s.try_receive();
  REQUIRE(next);
  CHECK(next->id == *y);
  REQUIRE_FALSE(next->value);
  CHECK(next->value.error().domain == 42);
  REQUIRE(s.try_submit(key, c, {4}));
  execute(queue);
  s.poll();
  auto bad = s.try_receive();
  REQUIRE(bad);
  REQUIRE_FALSE(bad->value);
  CHECK(bad->value.error().code == bg::compute_errc::invalid_output);
  first.reset();
  CHECK(s.held() == 0);
}

TEST_CASE("排队取消可先发布，已回执但未推进的计算仍可取消", "[background]") {
  caors::manual_executor queue{1};
  bg::service s{executor_ref{queue}, ops, 64}, other{executor_ref{queue}, ops, 64};
  auto a = input(), b = input(), c = input();
  auto x = s.try_submit(key, a, {4});
  auto y = s.try_submit(key, b, {4});
  REQUIRE(x);
  REQUIRE(y);
  CHECK_FALSE(other.cancel(*x));
  CHECK(s.cancel(*y));
  CHECK_FALSE(s.cancel(*y));
  CHECK(s.poll() == 1);
  auto cancelled = s.try_receive();
  REQUIRE(cancelled);
  CHECK(cancelled->id == *y);
  REQUIRE_FALSE(cancelled->value);
  CHECK(cancelled->value.error().code == bg::compute_errc::cancelled);
  REQUIRE(s.try_submit(key, c, {4}));
  execute(queue);
  CHECK(s.cancel(*x));
  CHECK(s.poll() == 1);
  auto late = s.try_receive();
  REQUIRE(late);
  CHECK(late->id == *x);
  REQUIRE_FALSE(late->value);
  CHECK(late->value.error().code == bg::compute_errc::cancelled);
  s.close();
  s.close();
  CHECK_FALSE(s.drained());
  CHECK(s.held() > 0);
  execute(queue);
  CHECK(s.poll() == 1);
  CHECK(s.drained());
  CHECK_FALSE(s.try_receive());
  CHECK(s.held() == 0);
}

TEST_CASE("拒绝不移动输入，接纳后保留投递错误，禁止宿主线程计算", "[background]") {
  caors::manual_executor queue{1};
  bg::service s{executor_ref{queue}, ops, 8};
  auto a = input();
  CHECK_FALSE(s.try_submit({2}, a, {1}));
  auto over = s.try_submit(key, a, {8});
  REQUIRE_FALSE(over);
  CHECK(over.error() == bg::submit_error::budget_exhausted);
  CHECK(a.size() == 1);
  CHECK(s.held() == 0);
  REQUIRE(s.try_submit(key, a, {1}));
  CHECK(queue.poll() == 1);
  s.poll();
  auto wrong = s.try_receive();
  REQUIRE(wrong);
  REQUIRE_FALSE(wrong->value);
  CHECK(wrong->value.error().code == bg::compute_errc::wrong_thread);
  queue.close();
  auto b = input();
  auto id = s.try_submit(key, b, {1});
  REQUIRE(id);
  CHECK_FALSE(s.cancel(*id));
  CHECK_FALSE(s.try_receive());
  CHECK(s.poll() == 1);
  auto rejected = s.try_receive();
  REQUIRE(rejected);
  REQUIRE_FALSE(rejected->value);
  CHECK(rejected->value.error().code == bg::compute_errc::dispatch);
  CHECK(rejected->value.error().dispatch == caors::submit_error::closed);
  CHECK(s.held() == 0);
}

TEST_CASE("结果可跨服务生命周期和线程释放", "[background]") {
  caors::manual_executor queue{1};
  std::optional<bg::completion> retained;
  {
    bg::service s{executor_ref{queue}, ops, 64};
    auto a = input();
    REQUIRE(s.try_submit(key, a, {8}));
    execute(queue);
    s.poll();
    retained = s.try_receive();
    s.close();
    CHECK(s.drained());
    CHECK(s.held() == 8);
  }
  REQUIRE(retained);
  REQUIRE(retained->value);
  CHECK(retained->value->view().front() == std::byte{1});
  std::thread release([item = std::move(retained)]() mutable { item.reset(); });
  release.join();
}

TEST_CASE("真实线程池连续派发并交替取消，结果移动赋值归还旧额度", "[background]") {
  caors::thread_pool pool({.worker_count = 1, .queue_capacity = 4});
  bg::service s{executor_ref{pool}, ops, 128};
  std::optional<bg::completion> held;
  for (unsigned i = 0; i < 128; ++i) {
    auto b = input();
    auto id = s.try_submit(key, b, {8});
    REQUIRE(id);
    if (i % 2)
      REQUIRE(s.cancel(*id));
    while (!s.poll())
      std::this_thread::yield();
    auto item = s.try_receive();
    REQUIRE(item);
    REQUIRE(item->id == *id);
    if (i % 2) {
      REQUIRE_FALSE(item->value);
      CHECK(item->value.error().code == bg::compute_errc::cancelled);
    } else {
      REQUIRE(item->value);
      held = std::move(item);
    }
    CHECK(s.held() == 8);
  }
  held.reset();
  CHECK(s.held() == 0);
  s.close();
  CHECK(s.drained());
  CHECK(pool.join());
}

// 测试只在工作线程 join 后观察原始地址与释放次数。
std::byte* produced{};
unsigned releases{};
enum class scenario : unsigned char {
  empty,
  direct,
  prefixed,
  oversized,
  invalid_size,
  overflow,
  missing,
  domain,
  tight,
  cancel,
  close
};
constexpr bg::operation_id owned_key{2};
caors::result<bg::owned_bytes, std::uint32_t> produce(std::span<const std::byte> in,
                                                      std::size_t limit) noexcept {
  if (limit != 4)
    return caors::unexpected{90u};
  const auto mode = static_cast<scenario>(in.front());
  if (mode == scenario::empty)
    return bg::owned_bytes::adopt({}, 0, 0);
  if (mode == scenario::missing)
    return bg::owned_bytes::adopt({}, 0, 1);
  produced = static_cast<std::byte*>(std::malloc(mode == scenario::prefixed ? 2 : 4));
  if (!produced)
    return caors::unexpected{91u};
  caors::unique_ptr<std::byte> data{produced, {nullptr, [](void*, void* ptr) noexcept {
                                                 ++releases;
                                                 std::free(ptr);
                                               }}};
  *data = in.front();
  const std::array header{std::byte{7}, std::byte{8}};
  if (mode == scenario::prefixed || mode == scenario::oversized)
    return bg::owned_bytes::adopt(std::move(data), 1, mode == scenario::prefixed ? 2 : 4, header);
  if (mode == scenario::invalid_size)
    return bg::owned_bytes::adopt(std::move(data), 2, 1);
  if (mode == scenario::overflow)
    return bg::owned_bytes::adopt(std::move(data), 1, std::numeric_limits<std::size_t>::max(),
                                  header);
  if (mode == scenario::domain)
    return caors::unexpected{42u};
  return bg::owned_bytes::adopt(std::move(data), 1, 4);
}
constexpr bg::operation mixed[]{ops[0], bg::operation::owned(owned_key, 64, 16, produce)};

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("Native 拒绝不支持的 Web 配置", "[background]") {
  auto make_service = [] {
    return bg::service{bg::web_backend{}, {ops, "manifest", "example.js"}, 64};
  };
  CHECK_THROWS_AS(make_service(), std::invalid_argument);
}

TEST_CASE("Native 操作必须恰好提供与模式匹配的入口", "[background]") {
  caors::manual_executor queue{1};
  bg::operation bad[]{mixed[1]};
  auto make_service = [&] { return bg::service{executor_ref{queue}, bad, 64}; };
  bad[0].compute = compute;
  CHECK_THROWS_AS(make_service(), std::invalid_argument);
  bad[0].compute_owned = nullptr;
  CHECK_THROWS_AS(make_service(), std::invalid_argument);
  bad[0].compute = nullptr;
  CHECK_THROWS_AS(make_service(), std::invalid_argument);
}
#endif

TEST_CASE("独占载荷直接接管，移动覆盖先释放旧块，结果可跨服务和线程销毁", "[background]") {
  releases = 0;
  caors::manual_executor queue{1};
  std::optional<bg::completion> held;
  {
    bg::service s{executor_ref{queue}, mixed, 64};
    for (unsigned i = 0; i < 2; ++i) {
      auto b = input(static_cast<unsigned char>(scenario::direct));
      REQUIRE(s.try_submit(owned_key, b, {4}));
      execute(queue);
      REQUIRE(s.poll() == 1);
      held = s.try_receive();
      REQUIRE(held);
      REQUIRE(held->value);
      CHECK(held->value->view().data() == produced);
      CHECK(held->value->view().size() == 1);
      CHECK(releases == i);
      CHECK(s.held() == 4);
    }
    auto b = input();
    REQUIRE(s.try_submit(key, b, {4}));
    execute(queue);
    REQUIRE(s.poll() == 1);
    auto normal = s.try_receive();
    REQUIRE(normal);
    REQUIRE(normal->value);
    CHECK(normal->value->view().size() == 1);
  }
  CHECK(held->value->view()[0] == std::byte{1});
  std::thread release([item = std::move(held)]() mutable { item.reset(); });
  release.join();
  CHECK(releases == 2);
}

TEST_CASE("独占结果校验、拼接、取消与关闭均只释放一次", "[background]") {
  caors::manual_executor queue{1};
  for (auto mode : {scenario::empty, scenario::prefixed, scenario::oversized,
                    scenario::invalid_size, scenario::overflow, scenario::missing, scenario::domain,
                    scenario::tight, scenario::cancel, scenario::close}) {
    CAPTURE(mode);
    releases = 0;
    auto b = input(static_cast<unsigned char>(mode == scenario::tight ? scenario::prefixed : mode));
    bg::service s{executor_ref{queue}, mixed, b.capacity() + 4 + (mode == scenario::tight ? 2 : 3)};
    auto id = s.try_submit(owned_key, b, {4});
    REQUIRE(id);
    if (mode == scenario::close)
      s.close();
    execute(queue);
    if (mode == scenario::cancel)
      CHECK(s.cancel(*id));
    REQUIRE(s.poll() == 1);
    auto item = s.try_receive();
    if (mode == scenario::close) {
      CHECK(s.drained());
      CHECK_FALSE(item);
    } else if (mode == scenario::empty || mode == scenario::prefixed) {
      REQUIRE(item);
      REQUIRE(item->value);
      auto bytes = item->value->view();
      if (mode == scenario::empty)
        CHECK(bytes.empty());
      else {
        REQUIRE(bytes.size() == 3);
        CHECK(bytes[0] == std::byte{7});
        CHECK(bytes[1] == std::byte{8});
        CHECK(bytes[2] == static_cast<std::byte>(scenario::prefixed));
      }
      CHECK(s.held() == 4);
      item.reset();
    } else {
      REQUIRE(item);
      REQUIRE_FALSE(item->value);
      auto error = item->value.error();
      if (mode == scenario::domain) {
        CHECK(error.code == bg::compute_errc::operation_failed);
        CHECK(error.domain == 42);
      } else if (mode == scenario::tight)
        CHECK(error.code == bg::compute_errc::budget_exhausted);
      else if (mode == scenario::cancel)
        CHECK(error.code == bg::compute_errc::cancelled);
      else
        CHECK(error.code == bg::compute_errc::invalid_output);
    }
    CHECK(releases == ((mode == scenario::empty || mode == scenario::missing) ? 0u : 1u));
    CHECK(s.held() == 0);
  }
}

struct inline_executor {
  caors::result<void, caors::submit_error> try_post(caors::work_item&& item) noexcept {
    item();
    return {};
  }
  caors::result<caors::continuation_permit, caors::submit_error> reserve_continuation() noexcept {
    return caors::unexpected{caors::submit_error::invalid};
  }
};

TEST_CASE("内联执行器不运行计算且不在提交栈发布", "[background]") {
  inline_executor ex;
  bg::service s{executor_ref{ex}, ops, 64};
  auto b = input();
  REQUIRE(s.try_submit(key, b, {1}));
  CHECK_FALSE(s.try_receive());
  CHECK(s.poll() == 1);
  auto item = s.try_receive();
  REQUIRE(item);
  REQUIRE_FALSE(item->value);
  CHECK(item->value.error().code == bg::compute_errc::wrong_thread);
}
}
