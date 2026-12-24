// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/background/service.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include <catch2/catch_all.hpp>
#include <thread>

namespace {
namespace bg = caors::background;
using caors::byte_buffer;
using caors::executor_ref;
constexpr bg::operation_id key{1, 1};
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
  CHECK_FALSE(s.try_submit({1, 2}, a, {1}));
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
