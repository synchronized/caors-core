// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "peer.h"

#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <latch>

namespace {
using namespace caors::execution;
using namespace execution_probe;

bool matches(admission expected, const thread_pool* pool = nullptr,
             std::size_t index = 0) noexcept {
  const auto worker = current_worker();
  const auto peer = peer_worker();
  return observe_executor() == expected && peer_executor() == expected &&
         (pool ? worker && worker->pool == pool && worker->index == index : !worker) &&
         (pool ? peer && peer->pool == pool && peer->index == index : !peer);
}
} // namespace

TEST_CASE("工作项在捕获对象析构后恢复外层上下文") {
  struct callback {
    bool& destroyed_inside;
    bool called{};
    void operator()() noexcept { called = true; }
    ~callback() {
      if (called)
        destroyed_inside = matches(admission::closed);
    }
  };
  manual_executor main{1, 0};
  bool destroyed_inside{};
  REQUIRE(main.try_post(work_item{callback{destroyed_inside}}));
  main.close();
  CHECK(main.poll() == 1);
  CHECK(destroyed_inside);
  CHECK(matches(admission::outside));
}

TEST_CASE("串行任务嵌套轮询时，宿主与模块依次读到各层执行器及同一个 worker") {
  thread_pool pool{{.worker_count = 1, .queue_capacity = 2, .continuation_capacity = 1}};
  serial_executor serial{executor_ref{pool}, 1, 0};
  manual_executor nested{1, 0};
  bool inside{}, before{}, after{}, outer{};
  REQUIRE(
      nested.try_post(work_item{[&]() noexcept { inside = matches(admission::closed, &pool); }}));
  nested.close();
  REQUIRE(serial.try_post(work_item{[&]() noexcept {
    before = matches(admission::full, &pool);
    const auto count = nested.poll();
    after = count == 1 && matches(admission::full, &pool) && !pool.join();
  }}));
  std::latch sampled{1};
  REQUIRE(pool.try_post(work_item{[&]() noexcept {
    outer = matches(admission::available, &pool);
    sampled.count_down();
  }}));
  sampled.wait();
  REQUIRE(pool.join());
  CHECK(before);
  CHECK(inside);
  CHECK(after);
  CHECK(outer);
  CHECK(matches(admission::outside));
}

TEST_CASE("两个 worker 与外部轮询线程分别维护自己的上下文") {
  thread_pool pool{{.worker_count = 2, .queue_capacity = 2}};
  std::latch arrived{2}, resume{1};
  std::array<std::size_t, 2> indices{2, 2};
  std::array<bool, 2> observed{};
  for (std::size_t i = 0; i < indices.size(); ++i) {
    REQUIRE(pool.try_post(work_item{[&, i]() noexcept {
      const auto worker = current_worker();
      if (worker)
        indices[i] = worker->index;
      arrived.count_down();
      resume.wait();
      observed[i] = matches(admission::closed, &pool, indices[i]);
    }}));
  }
  arrived.wait();
  pool.close();
  manual_executor main{1, 1};
  bool polled{};
  REQUIRE(main.try_post(work_item{[&]() noexcept { polled = matches(admission::available); }}));
  const auto count = main.poll();
  const auto outside = matches(admission::outside);
  resume.count_down();
  REQUIRE(pool.join());
  CHECK(count == 1);
  CHECK(polled);
  CHECK(outside);
  CHECK(observed[0]);
  CHECK(observed[1]);
  CHECK(indices[0] < 2);
  CHECK(indices[1] < 2);
  CHECK(indices[0] != indices[1]);
}
