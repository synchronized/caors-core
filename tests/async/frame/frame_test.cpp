// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "task_probe.h"

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"

#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#endif

namespace {
using namespace frame_probe;
using caors::async::async_runtime;

task parent(executor_ref target, lifetime, int& child_destructions, int& phase) {
  co_await peer_child(target, lifetime{child_destructions}, phase);
  phase = 10 * phase + child_destructions;
}

task chain(std::size_t depth, std::size_t& completed) {
  if (depth)
    co_await chain(depth - 1, completed);
  ++completed;
}

TEST_CASE("未启动的惰性帧由移走后的唯一句柄释放") {
  manual_executor target{1, 0};
  int destroyed{}, phase{};
  {
    auto child = peer_child(executor_ref{target}, lifetime{destroyed}, phase);
    auto owner = std::move(child);
    CHECK(destroyed == 0);
    CHECK(phase == 0);
  }
  CHECK(destroyed == 1);
  CHECK(phase == 0);
}

TEST_CASE("子帧跨模块切换执行器，父帧凭关闭前的许可返回") {
  manual_executor home{1, 1}, other{0, 1};
  int root_destructions{}, child_destructions{}, phase{};
  {
    async_runtime runtime;
    auto op = runtime.root_scope().spawn(
        parent(executor_ref{other}, lifetime{root_destructions}, child_destructions, phase),
        executor_ref{home});
    REQUIRE(op);
    CHECK(home.poll() == 1);
    CHECK(phase == 1);
    home.close();
    other.close();
    CHECK(home.state() == executor_state::draining);
    CHECK(other.poll() == 1);
    CHECK(phase == 2);
    CHECK(child_destructions == 0);
    CHECK_FALSE(op->ready());
    CHECK(home.poll() == 1);
    CHECK(phase == 21);
    CHECK(op->ready());
    CHECK(root_destructions == 1);
    CHECK(home.state() == executor_state::stopped);
  }
  CHECK(root_destructions == 1);
  CHECK(child_destructions == 1);
}

TEST_CASE("跨域前任一许可不足时在原域继续，已取得的许可归还") {
  for (const bool home_full : {false, true}) {
    manual_executor home{1, home_full ? 0u : 1u}, other{0, home_full ? 1u : 0u};
    int root_destructions{}, child_destructions{}, phase{};
    async_runtime runtime;
    auto op = runtime.root_scope().spawn(
        parent(executor_ref{other}, lifetime{root_destructions}, child_destructions, phase),
        executor_ref{home});
    REQUIRE(op);
    CHECK(home.poll() == 1);
    CHECK(op->ready());
    CHECK(phase == 11);
    other.close();
    CHECK(other.state() == executor_state::stopped);
  }
}

TEST_CASE("同域深层等待与返回共用一次投递，根帧在接纳失败后可重试") {
  manual_executor full{0, 0}, home{1, 0};
  std::size_t completed{};
  constexpr std::size_t depth = 4096;
  async_runtime runtime;
  auto pending = chain(depth, completed);
  const auto first = runtime.root_scope().spawn(std::move(pending), executor_ref{full});
  REQUIRE_FALSE(first);
  CHECK(first.error() == submit_error::full);
  CHECK(completed == 0);
  auto op = runtime.root_scope().spawn(std::move(pending), executor_ref{home});
  REQUIRE(op);
  home.close();
  CHECK(home.poll() == 1);
  CHECK(op->ready());
  CHECK(completed == depth + 1);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("两个线程池分别恢复父子帧") {
  thread_pool home{{.worker_count = 2, .queue_capacity = 1, .continuation_capacity = 1}};
  thread_pool other{{.worker_count = 1, .queue_capacity = 0, .continuation_capacity = 1}};
  for (unsigned i = 0; i < 32; ++i) {
    int root_destructions{}, child_destructions{}, phase{};
    async_runtime runtime;
    auto op = runtime.root_scope().spawn(
        parent(executor_ref{other}, lifetime{root_destructions}, child_destructions, phase),
        executor_ref{home});
    REQUIRE(op);
    while (!runtime.drained())
      std::this_thread::yield();
    CHECK(phase == 21);
    CHECK(child_destructions == 1);
  }
  REQUIRE(home.join());
  REQUIRE(other.join());
}
#endif
} // namespace
