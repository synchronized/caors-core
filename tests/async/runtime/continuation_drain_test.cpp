// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/current.h"
#include "caors/execution/manual_executor.h"
#include <catch2/catch_all.hpp>

#include "caors/execution/thread_pool.h"
#include <array>
#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <latch>
#include <random>
#endif
#include <memory>
#include <thread>
#include <vector>

namespace {
using namespace caors;
using namespace caors::execution;

struct observation {
  std::weak_ptr<int> frame;
  unsigned resumes{};
  std::thread::id thread;
  const thread_pool* pool{};
  bool on_executor{};
};

task<int> observe(shared_operation<int> pending, observation& seen, std::shared_ptr<int> frame) {
  const auto result = co_await pending;
  ++seen.resumes;
  seen.thread = std::this_thread::get_id();
  seen.on_executor = current_executor().has_value();
  if (auto worker = current_worker())
    seen.pool = worker->pool;
  co_return *result + *frame;
}

auto spawn_waiter(async_runtime& rt, executor_ref home, shared_operation<int> op,
                  observation& seen) {
  // 唯一强引用随协程参数进入帧；结果句柄仍存活时即可检查帧已释放。
  auto frame = std::make_shared<int>(1);
  seen.frame = frame;
  return rt.root_scope().spawn(observe(op, seen, std::move(frame)), home);
}

#if CAORS_HAS_BACKGROUND_THREADS
template <class E>
void complete_during_drain(E& home, async_runtime& rt, completion_source<int>& source,
                           unsigned capacity, unsigned& ran) {
  auto reserved = home.reserve_continuation();
  CHECK((!reserved && reserved.error() == submit_error::full));
  std::barrier phases{2};
  bool completed{}, duplicate{};
  std::jthread producer([&] {
    phases.arrive_and_wait();
    phases.arrive_and_wait();
    completed = source.try_set_value(41);
    duplicate = source.try_set_cancelled();
  });
  phases.arrive_and_wait();
  for (unsigned i = 0; i < capacity; ++i)
    CHECK(home.try_post(work_item{[&ran]() noexcept { ++ran; }}));
  work_item rejected{[]() noexcept {}};
  const auto full = home.try_post(std::move(rejected));
  CHECK((!full && full.error() == submit_error::full && rejected));
  home.close();
  rt.close();
  const auto closed = home.try_post(std::move(rejected));
  CHECK((!closed && closed.error() == submit_error::closed && rejected));
  const auto late = home.reserve_continuation();
  CHECK((!late && late.error() == submit_error::closed));
  phases.arrive_and_wait();
  producer.join();
  CHECK(completed);
  CHECK_FALSE(duplicate);
  CHECK(home.state() == executor_state::draining);
  CHECK(rt.active_operations() == 1);
  CHECK_FALSE(rt.drained());
}

TEST_CASE("P05-A 手动执行器在满队列关闭后由原轮询线程恢复一次", "[p05][drain]") {
  manual_executor home{1, 1};
  async_runtime rt;
  auto op = make_completion<int>(rt);
  REQUIRE(op);
  observation seen;
  auto joined = spawn_waiter(rt, executor_ref{home}, op->second, seen);
  REQUIRE(joined);
  REQUIRE(home.poll() == 1);
  unsigned ran{};
  complete_during_drain(home, rt, op->first, 1, ran);
  CHECK_FALSE(joined->ready());
  CHECK_FALSE(seen.frame.expired());
  CHECK(home.poll_n(1) == 1);
  CHECK(ran == 1);
  CHECK(seen.resumes == 0);
  CHECK(home.poll() == 1);
  REQUIRE(joined->ready());
  CHECK(std::move(*joined).get() == 42);
  CHECK(seen.resumes == 1);
  CHECK(seen.thread == std::this_thread::get_id());
  CHECK(seen.on_executor);
  CHECK(seen.pool == nullptr);
  CHECK(seen.frame.expired());
  CHECK(rt.drained());
  CHECK(home.state() == executor_state::stopped);
}

TEST_CASE("P05-A 单 worker 池在满队列关闭后回到原池恢复一次", "[p05][drain]") {
  thread_pool home{{.worker_count = 1, .queue_capacity = 2, .continuation_capacity = 1}};
  async_runtime rt;
  auto op = make_completion<int>(rt);
  REQUIRE(op);
  observation seen;
  auto joined = spawn_waiter(rt, executor_ref{home}, op->second, seen);
  REQUIRE(joined);
  // 同一 worker 按 FIFO 进入该任务，证明前面的协程已经完成挂起登记。
  std::latch blocked{1}, release{1};
  REQUIRE(home.try_post(work_item{[&]() noexcept {
    blocked.count_down();
    release.wait();
  }}));
  blocked.wait();
  unsigned ran{};
  complete_during_drain(home, rt, op->first, 2, ran);
  CHECK_FALSE(joined->ready());
  CHECK_FALSE(seen.frame.expired());
  release.count_down();
  REQUIRE(home.join());
  REQUIRE(joined->ready());
  CHECK(std::move(*joined).get() == 42);
  CHECK(ran == 2);
  CHECK(seen.resumes == 1);
  CHECK(seen.thread != std::this_thread::get_id());
  CHECK(seen.on_executor);
  CHECK(seen.pool == &home);
  CHECK(seen.frame.expired());
  CHECK(rt.drained());
  CHECK(home.state() == executor_state::stopped);
}

#endif

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("创建外部生产者与为每个挂起等待者预约席位是两个时点", "[p05][admission]") {
  manual_executor home{1, 0};
  async_runtime rt;
  auto op = make_completion<int>(rt);
  REQUIRE(op);
  observation first;
  auto failed = spawn_waiter(rt, executor_ref{home}, op->second, first);
  REQUIRE(failed);
  REQUIRE(home.poll() == 1);
  REQUIRE(failed->ready());
  CHECK_THROWS_AS(std::move(*failed).get(), std::runtime_error);
  CHECK(first.frame.expired());
  CHECK(first.resumes == 0);
  CHECK(rt.active_operations() == 1);
  REQUIRE(op->first.try_set_value(41));
  observation second;
  auto ready = spawn_waiter(rt, executor_ref{home}, op->second, second);
  REQUIRE(ready);
  REQUIRE(home.poll() == 1);
  CHECK(std::move(*ready).get() == 42);
  CHECK(second.frame.expired());
  CHECK(rt.drained());
}
#endif
TEST_CASE("一个普通席位可让一百个等待者回到宿主执行器", "[p05][drain]") {
  manual_executor home{1};
  async_runtime rt;
  auto op = make_completion<int>(rt);
  REQUIRE(op);
  std::array<observation, 100> observations;
  std::vector<join_handle<int>> waiters;
  for (auto& seen : observations) {
    auto joined = spawn_waiter(rt, executor_ref{home}, op->second, seen);
    REQUIRE(joined);
    waiters.push_back(std::move(*joined));
    REQUIRE(home.poll() == 1);
    REQUIRE_FALSE(waiters.back().ready());
  }
  home.close();
  rt.close();
  REQUIRE(op->first.try_set_value(41));
  REQUIRE(home.poll() == observations.size());
  for (std::size_t i = 0; i < waiters.size(); ++i) {
    REQUIRE(waiters[i].ready());
    CHECK(std::move(waiters[i]).get() == 42);
    CHECK(observations[i].resumes == 1);
    CHECK(observations[i].on_executor);
    CHECK(observations[i].thread == std::this_thread::get_id());
    CHECK(observations[i].frame.expired());
  }
  CHECK(rt.drained());
  CHECK(home.state() == executor_state::stopped);
}

#if CAORS_HAS_BACKGROUND_THREADS && CAORS_HAS_EXCEPTIONS
TEST_CASE("固定种子交错完成、场景取消、关闭和宿主轮询", "[p05][interleaving]") {
  constexpr unsigned waves = 4;
  constexpr std::size_t count = 32;
  for (unsigned seed : {41U, 103U, 20261206U}) {
    std::mt19937 schedule{seed};
    for (unsigned round = 0; round < 32; ++round) {
      const auto publish_at = schedule() % waves;
      const auto cancel_at = schedule() % waves;
      const auto close_at = schedule() % waves;
      std::array<unsigned, waves> budgets{};
      for (auto& budget : budgets)
        budget = 1 + schedule() % count;
      CAPTURE(seed, round, publish_at, cancel_at, close_at);

      manual_executor home{1};
      async_runtime rt;
      auto scene = rt.root_scope().make_child();
      auto op = make_completion<int>(rt);
      REQUIRE(op);
      std::array<observation, count> seen;
      std::array<unsigned, count> exits{};
      std::vector<join_handle<int>> handles;
      const auto script = [](shared_operation<int> source, observation& obs, unsigned& exits,
                             std::shared_ptr<int> frame) -> task<int> {
        // 退出探针在成功和取消路径都执行，且必须由宿主轮询线程驱动。
        struct exit_probe {
          observation& obs;
          unsigned& exits;
          ~exit_probe() {
            ++exits;
            obs.thread = std::this_thread::get_id();
            obs.on_executor = current_executor().has_value();
          }
        } guard{obs, exits};
        auto value = co_await source;
        ++obs.resumes;
        co_return *value + *frame;
      };
      for (std::size_t i = 0; i < count; ++i) {
        auto frame = std::make_shared<int>(1);
        seen[i].frame = frame;
        auto& owner = i % 2 == 0 ? scene : rt.root_scope();
        auto h = owner.spawn(script(op->second, seen[i], exits[i], std::move(frame)),
                             executor_ref{home});
        REQUIRE(h);
        handles.push_back(std::move(*h));
        REQUIRE(home.poll() == 1);
        REQUIRE_FALSE(handles.back().ready());
      }
      unsigned ordinary{};
      REQUIRE(home.try_post(work_item{[&]() noexcept { ++ordinary; }}));
      std::barrier boundary{4};
      const auto drive = [&](auto action) {
        for (unsigned wave = 0; wave < waves; ++wave) {
          boundary.arrive_and_wait();
          action(wave);
          boundary.arrive_and_wait();
        }
      };
      bool published{}, duplicate{};
      std::jthread producer{[&] {
        drive([&](unsigned wave) {
          if (wave == publish_at) {
            published = op->first.try_set_value(41);
            duplicate = op->first.try_set_cancelled();
          }
        });
      }};
      std::jthread cancel{[&] {
        drive([&](unsigned wave) {
          if (wave == cancel_at)
            scene.request_cancel();
        });
      }};
      std::jthread close{[&] {
        drive([&](unsigned wave) {
          if (wave == close_at) {
            rt.close();
            home.close();
          }
        });
      }};
      drive([&](unsigned wave) { home.poll_n(budgets[wave]); });
      producer.join();
      cancel.join();
      close.join();
      home.poll();
      CHECK(published);
      CHECK_FALSE(duplicate);
      CHECK(ordinary == 1);
      for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(i);
        auto& h = handles[i];
        REQUIRE(h.ready());
        if (i % 2 != 0 || publish_at < cancel_at)
          CHECK_FALSE(h.cancelled());
        if (i % 2 == 0 && cancel_at < publish_at)
          CHECK(h.cancelled());
        if (h.cancelled()) {
          CHECK_THROWS_AS(std::move(h).get(), operation_cancelled);
          CHECK(seen[i].resumes == 0);
        } else {
          CHECK(std::move(h).get() == 42);
          CHECK(seen[i].resumes == 1);
        }
        CHECK(exits[i] == 1);
        CHECK(seen[i].thread == std::this_thread::get_id());
        CHECK(seen[i].on_executor);
        CHECK(seen[i].frame.expired());
      }
      CHECK(scene.empty());
      CHECK(rt.drained());
      CHECK(home.state() == executor_state::stopped);
      CHECK(home.poll() == 0);
    }
  }
}
#endif
} // namespace
