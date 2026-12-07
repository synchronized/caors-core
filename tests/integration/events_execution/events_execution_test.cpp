// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/events_execution.h"

#include "caors/base/config.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

using namespace caors;

TEST_CASE("被拒绝的事件可重投，断开或销毁事件源不撤回已有工作") {
  execution::manual_executor game{1};
  execution::work_item retry;
  std::weak_ptr<int> lifetime;
  std::array<bool, 2> deliveries{};
  std::size_t count = 0;
  {
    events::signal<void(const std::string&)> source;
    auto owner = std::make_shared<int>(0);
    lifetime = owner;
    auto connection = integration::connect_on(
        events::sink<void(const std::string&)>{source}, execution::executor_ref{game},
        [&, owner = std::move(owner),
         sequence = std::make_unique<unsigned>(0)](const std::string& value) noexcept {
          if (count < deliveries.size())
            deliveries[count] = value == (count == 0 ? "level-A" : "level-B");
          ++count;
          *owner = ++*sequence;
        },
        [&](execution::submit_error reason, execution::work_item&& work) {
          REQUIRE(reason == execution::submit_error::full);
          retry = std::move(work);
        });
    std::string name = "level-A";
    source.emit(name);
    name = "level-B";
    source.emit(name);
    REQUIRE(retry);
    REQUIRE(connection.disconnect());
    source.emit("ignored");
  }
  REQUIRE_FALSE(lifetime.expired());
  REQUIRE(game.poll() == 1);
  {
    auto observed = lifetime.lock();
    REQUIRE(observed);
    CHECK(*observed == 1);
  }
  REQUIRE(game.try_post(std::move(retry)));
  game.close();
  REQUIRE(game.poll() == 1);
  CHECK(lifetime.expired());
  REQUIRE(count == 2);
  CHECK(deliveries[0]);
  CHECK(deliveries[1]);
}

TEST_CASE("关闭的执行器在发布线程归还完整事件工作项") {
  execution::manual_executor game{1};
  game.close();
  events::signal<void(const int&)> source;
  int delivered = 0;
  execution::work_item pending;
  auto connection = integration::connect_on(
      events::sink<void(const int&)>{source}, execution::executor_ref{game},
      [&](int value) noexcept { delivered = value; },
      [&](execution::submit_error&& reason, execution::work_item&& work) {
        REQUIRE(reason == execution::submit_error::closed);
        pending = std::move(work);
      });
  source.emit(42);
  REQUIRE(connection.disconnect());
  REQUIRE(pending);
  CHECK(delivered == 0);
  pending();
  CHECK(delivered == 42);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("事件复制失败沿发布路径传播并保留订阅") {
  struct payload {
    bool fail = true;
    payload() = default;
    payload(const payload& other) : fail(other.fail) {
      if (fail)
        throw std::runtime_error("copy");
    }
    payload(payload&&) noexcept = default;
  };
  execution::manual_executor game{1};
  events::signal<void(const payload&)> source;
  int calls = 0, rejections = 0;
  auto connection = integration::connect_on(
      events::sink<void(const payload&)>{source}, execution::executor_ref{game},
      [&](const payload&) noexcept { ++calls; },
      [&](execution::submit_error, execution::work_item&&) { ++rejections; });
  payload event;
  REQUIRE_THROWS_AS(source.emit(event), std::runtime_error);
  CHECK(game.poll() == 0);
  event.fail = false;
  source.emit(event);
  REQUIRE(game.poll() == 1);
  CHECK(calls == 1);
  CHECK(rejections == 0);
}
#endif

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("工作线程发布事件后由主线程调用监听函数") {
  execution::manual_executor game{1};
  execution::thread_pool producer{{.worker_count = 1, .queue_capacity = 1}};
  events::signal<void(const int&)> source;
  std::thread::id published, received;
  bool rejected = false;
  auto connection = integration::connect_on(
      events::sink<void(const int&)>{source}, execution::executor_ref{game},
      [&](int) noexcept { received = std::this_thread::get_id(); },
      [&](execution::submit_error, execution::work_item&&) { rejected = true; });
  REQUIRE(producer.try_post(execution::work_item{[&]() noexcept {
    published = std::this_thread::get_id();
    source.emit(1);
  }}));
  REQUIRE(producer.join());
  CHECK_FALSE(rejected);
  CHECK(published != std::this_thread::get_id());
  REQUIRE(connection.disconnect());
  REQUIRE(game.poll() == 1);
  CHECK(received == std::this_thread::get_id());
}
#endif
