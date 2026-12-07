// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/events_async.h"

#include "caors/events/dispatcher.h"
#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>
#include <functional>
#include <string>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#endif

namespace {
using namespace caors;

TEST_CASE("只观察开始等待后的首个事件，关闭执行器后仍能取回载荷") {
  async::async_runtime runtime;
  execution::manual_executor game{1};
  events::dispatcher events;
  auto source = events.sink<std::string>();
  auto wait =
      runtime.root_scope().spawn(integration::await_event(source), execution::executor_ref{game});
  REQUIRE(wait);
  events.trigger(std::string{"before"});
  REQUIRE(game.poll() == 1);
  REQUIRE(source.size() == 1);
  game.close();
  std::string name = "scene";
  events.trigger(name);
  REQUIRE(source.empty());
  name = "changed";
  events.trigger(name);
  REQUIRE_FALSE(wait->ready());
  REQUIRE(game.poll() == 1);
  CHECK(*std::move(*wait).get() == "scene");
  CHECK(runtime.drained());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("事件与撤回等待按完成顺序结算，并在原执行域收回订阅") {
  const bool event_first = GENERATE(false, true);
  async::async_runtime runtime;
  execution::manual_executor game{1};
  events::dispatcher events;
  auto source = events.sink<int>();
  auto wait =
      runtime.root_scope().spawn(integration::await_event(source), execution::executor_ref{game});
  REQUIRE(wait);
  REQUIRE(game.poll() == 1);
  if (event_first)
    events.trigger(17);
#if CAORS_HAS_BACKGROUND_THREADS
  std::thread worker{[&] { wait->request_cancel(); }};
  worker.join();
#else
  wait->request_cancel();
#endif
  if (!event_first) {
    CHECK(source.size() == 1);
    const bool publish_before_resume = GENERATE(false, true);
    if (publish_before_resume)
      events.trigger(42);
  }
  game.close();
  REQUIRE(game.poll() == 1);
  REQUIRE(wait->ready());
  if (event_first) {
    CHECK(*std::move(*wait).get() == 17);
  } else {
    CHECK(wait->cancelled());
    CHECK_THROWS_AS(std::move(*wait).get(), async::operation_cancelled);
  }
  CHECK(source.empty());
  events.trigger(42);
  CHECK(game.poll() == 0);
  CHECK(runtime.drained());
}

TEST_CASE("运行时额度或续体席位不足时不遗留订阅") {
  const bool exhaust_operations = GENERATE(false, true);
  async::async_runtime runtime{{.max_active_operations = exhaust_operations ? 1u : 2u}};
  execution::manual_executor game{1, 0};
  events::dispatcher events;
  auto source = events.sink<int>();
  auto wait =
      runtime.root_scope().spawn(integration::await_event(source), execution::executor_ref{game});
  REQUIRE(wait);
  REQUIRE(game.poll() == 1);
  REQUIRE(wait->ready());
  CHECK_THROWS_AS(std::move(*wait).get(), std::runtime_error);
  CHECK(source.empty());
  CHECK(runtime.drained());
}

TEST_CASE("事件源销毁或清除订阅会唤醒等待者") {
  const bool clear_first = GENERATE(false, true);
  async::async_runtime runtime;
  execution::manual_executor game{1};
  auto events = std::make_unique<events::dispatcher>();
  auto wait = runtime.root_scope().spawn(integration::await_event(events->sink<int>()),
                                         execution::executor_ref{game});
  REQUIRE(wait);
  REQUIRE(game.poll() == 1);
  if (clear_first)
    events->sink<int>().clear();
  else
    events.reset();
  REQUIRE(game.poll() == 1);
  REQUIRE(wait->cancelled());
  CHECK_THROWS_AS(std::move(*wait).get(), async::operation_cancelled);
  CHECK(runtime.drained());
}

struct copy_probe {
  std::function<void()> on_copy;
  explicit copy_probe(std::function<void()> action) : on_copy(std::move(action)) {}
  copy_probe(const copy_probe& other) : on_copy(other.on_copy) { on_copy(); }
};

TEST_CASE("载荷复制重入、抛错与取消竞争均只唤醒一次") {
  const bool cancel_in_copy = GENERATE(false, true);
  async::async_runtime runtime;
  execution::manual_executor game{1};
  events::signal<void(const copy_probe&)> source;
  auto wait = runtime.root_scope().spawn(
      integration::await_event(events::sink<void(const copy_probe&)>{source}),
      execution::executor_ref{game});
  REQUIRE(wait);
  REQUIRE(game.poll() == 1);
  unsigned copies = 0;
  copy_probe nested{[&] { ++copies; }};
  copy_probe event{[&] {
    ++copies;
    source.emit(nested);
    if (cancel_in_copy)
      wait->request_cancel();
    throw std::runtime_error{"copy"};
  }};
  REQUIRE_NOTHROW(source.emit(event));
  REQUIRE(source.empty());
  REQUIRE(game.poll() == 1);
  REQUIRE(wait->ready());
  if (cancel_in_copy)
    CHECK_THROWS_AS(std::move(*wait).get(), async::operation_cancelled);
  else
    CHECK_THROWS_WITH(std::move(*wait).get(), "copy");
  CHECK(copies == 1);
  CHECK(game.poll() == 0);
  CHECK(runtime.drained());
}
#endif

} // namespace
