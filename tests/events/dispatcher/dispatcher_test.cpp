// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/events.h"

#include "caors/containers/vector.h"
#include "caors/events/connection.h"
#include "caors/memory/tracking.h"

#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif
#include <catch2/catch_all.hpp>
#include <memory>
#include <stdexcept>

namespace {

struct value_event {
  int value = 0;
};

struct other_event {
  int value = 0;
};

} // namespace

TEST_CASE("events - dispatcher enqueues events until update", "[events]") {
  caors::events::dispatcher dispatcher;
  int total = 0;

  auto add = [&](const value_event& event) { total += event.value; };
  caors::events::connection current = dispatcher.sink<value_event>().connect(add);

  dispatcher.enqueue(value_event{3});

  CHECK(total == 0);
  CHECK(dispatcher.size<value_event>() == 1);
  CHECK(dispatcher.size() == 1);

  dispatcher.update<value_event>();

  CHECK(total == 3);
  CHECK(dispatcher.empty<value_event>());
  CHECK(dispatcher.empty());

  CHECK(current.disconnect());
}

TEST_CASE("events - dispatcher update by type only dispatches that type", "[events]") {
  caors::events::dispatcher dispatcher;
  int first_total = 0;
  int second_total = 0;

  auto add_first = [&](const value_event& event) { first_total += event.value; };
  auto add_second = [&](const other_event& event) { second_total += event.value; };

  caors::events::connection first = dispatcher.sink<value_event>().connect(add_first);
  caors::events::connection second = dispatcher.sink<other_event>().connect(add_second);

  dispatcher.enqueue(value_event{2});
  dispatcher.enqueue(other_event{5});
  dispatcher.update<value_event>();

  CHECK(first_total == 2);
  CHECK(second_total == 0);
  CHECK(dispatcher.empty<value_event>());
  CHECK(dispatcher.size<other_event>() == 1);

  dispatcher.update();

  CHECK(second_total == 5);
  CHECK(dispatcher.empty());

  CHECK(first.disconnect());
  CHECK(second.disconnect());
}

TEST_CASE("events - dispatcher keeps queued event order for one type", "[events]") {
  caors::events::dispatcher dispatcher;
  caors::containers::vector<int> observed;

  auto record = [&](const value_event& event) { observed.push_back(event.value); };
  caors::events::connection current = dispatcher.sink<value_event>().connect(record);

  dispatcher.enqueue(value_event{1});
  dispatcher.enqueue(value_event{2});
  dispatcher.emplace<value_event>(3);
  dispatcher.update();

  REQUIRE(observed.size() == 3);
  CHECK(observed[0] == 1);
  CHECK(observed[1] == 2);
  CHECK(observed[2] == 3);

  CHECK(current.disconnect());
}

TEST_CASE("全量派发在第一个回调前固定全部类型的批次", "[events]") {
  for (bool reverse : {false, true}) {
    caors::events::dispatcher dispatcher;
    caors::containers::vector<int> seen;
    if (reverse)
      (void)dispatcher.sink<other_event>();
    auto a = dispatcher.sink<value_event>().connect([&](const value_event& event) {
      seen.push_back(event.value);
      if (event.value == 1) {
        dispatcher.enqueue(value_event{4});
        dispatcher.enqueue(other_event{5});
        (void)dispatcher.sink<int>().connect([&](const int& v) { seen.push_back(v); });
        dispatcher.enqueue(6);
      }
    });
    auto b = dispatcher.sink<other_event>().connect(
        [&](const other_event& event) { seen.push_back(event.value); });
    dispatcher.enqueue(value_event{1});
    dispatcher.enqueue(other_event{2});
    dispatcher.enqueue(value_event{3});
    dispatcher.update();
    CHECK(seen == (reverse ? caors::containers::vector<int>{2, 1, 3}
                           : caors::containers::vector<int>{1, 3, 2}));
    REQUIRE(dispatcher.size() == 3);
    seen.clear();
    dispatcher.update();
    CHECK(seen == (reverse ? caors::containers::vector<int>{5, 4, 6}
                           : caors::containers::vector<int>{4, 5, 6}));
    CHECK(a.disconnect());
    CHECK(b.disconnect());
  }
}

TEST_CASE("嵌套派发单独取得新事件，外层继续原批次", "[events]") {
  caors::events::dispatcher dispatcher;
  caors::containers::vector<int> seen;
  auto current = dispatcher.sink<int>().connect([&](const int& n) {
    seen.push_back(n);
    if (n == 1) {
      dispatcher.enqueue(3);
      dispatcher.update<int>();
      CHECK(n == 1);
    }
  });
  dispatcher.enqueue(1);
  dispatcher.enqueue(2);
  dispatcher.update();
  CHECK(seen == caors::containers::vector<int>{1, 3, 2});
  CHECK(dispatcher.empty());
  CHECK(current.disconnect());
}

TEST_CASE("满载与关闭拒绝前保留载荷，已接纳的事件仍可排空", "[events]") {
  using namespace caors::events;
  dispatcher events{nullptr, 2};
  auto first = std::make_unique<int>(12);
  REQUIRE(events.try_enqueue(std::move(first)));
  bool flag = true;
  REQUIRE(events.try_enqueue(flag));
  CHECK(events.size<const bool>() == 1);
  auto unused = std::make_unique<int>(21);
  const auto full = events.try_enqueue(std::move(unused));
  REQUIRE_FALSE(full);
  CHECK(full.error() == enqueue_error::full);
  REQUIRE(unused);
  auto on_item = events.sink<std::unique_ptr<int>>().connect([&](const auto& item) {
    CHECK(*item == 12);
    REQUIRE(events.try_enqueue(std::move(unused)));
    events.close();
    events.close();
  });
  events.update();
  REQUIRE(events.closed());
  CHECK(events.size() == 1);
  CHECK_FALSE(unused);
  auto last = std::make_unique<int>(1);
  const auto closed = events.try_emplace<std::unique_ptr<int>>(std::move(last));
  REQUIRE_FALSE(closed);
  CHECK(closed.error() == enqueue_error::closed);
  CHECK(last);
  CHECK(on_item.disconnect());
  events.update();
  CHECK(events.empty());

  dispatcher zero{nullptr, 0};
  CHECK(zero.try_enqueue(1).error() == enqueue_error::full);
  zero.close();
  CHECK(zero.try_enqueue(1).error() == enqueue_error::closed);
}

TEST_CASE("关闭后清空所有待发事件，当前回调继续借用载荷", "[events]") {
  caors::events::dispatcher events;
  auto held = std::make_shared<int>(9);
  std::weak_ptr<int> weak = held;
  int calls = 0;
  auto current = events.sink<std::shared_ptr<int>>().connect([&](const auto& item) {
    ++calls;
    events.enqueue(4);
    events.close();
    events.clear();
    CHECK(events.empty());
    CHECK(*item == 9);
  });
  events.enqueue(held);
  events.enqueue(std::move(held));
  events.enqueue(3);
  events.update();
  CHECK(calls == 1);
  CHECK(weak.expired());
  CHECK(current.disconnect());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("首次入队分配失败后可重试同一类型并正常参与全量派发", "[events]") {
  std::size_t requests = 0;
  for (std::size_t fail = 0; fail <= requests; ++fail) {
    caors::tests::failing_resource resource;
    {
      caors::events::dispatcher events{&resource, 1};
      auto item = std::make_unique<int>(17);
      const auto before = resource.allocations;
      if (fail == 0) {
        REQUIRE(events.try_enqueue(std::move(item)));
        requests = resource.allocations - before;
      } else {
        resource.fail_at = before + fail;
        REQUIRE_THROWS_AS(events.try_enqueue(std::move(item)), std::bad_alloc);
        REQUIRE(item);
        REQUIRE(events.empty());
        REQUIRE(events.try_enqueue(std::move(item)));
      }
      int seen = 0;
      auto c = events.sink<std::unique_ptr<int>>().connect([&](const auto& v) { seen = *v; });
      events.update();
      CHECK(seen == 17);
      CHECK(events.empty());
      CHECK(c.disconnect());
    }
    CHECK(resource.bytes_in_use == 0);
  }
}

TEST_CASE("冻结批次时分配失败不开始派发，恢复后可完整重试", "[events]") {
  std::size_t requests = 0;
  for (std::size_t fail = 0; fail <= requests; ++fail) {
    caors::tests::failing_resource resource;
    {
      caors::events::dispatcher events{&resource};
      caors::containers::vector<int> seen;
      auto a = events.sink<int>().connect([&](const int& n) { seen.push_back(n); });
      auto b = events.sink<other_event>().connect([&](const auto& e) { seen.push_back(e.value); });
      events.enqueue(1);
      events.enqueue(other_event{2});
      const auto before = resource.allocations;
      if (fail == 0) {
        events.update();
        requests = resource.allocations - before;
      } else {
        resource.fail_at = before + fail;
        REQUIRE_THROWS_AS(events.update(), std::bad_alloc);
        REQUIRE(seen.empty());
        REQUIRE(events.size() == 2);
        events.update();
      }
      CHECK(seen == caors::containers::vector<int>{1, 2});
      CHECK(a.disconnect());
      CHECK(b.disconnect());
    }
    CHECK(resource.bytes_in_use == 0);
  }
}

TEST_CASE("回调抛出后保留原批次余项并排在新事件之前", "[events]") {
  caors::events::dispatcher events;
  caors::containers::vector<int> seen;
  auto first = events.sink<int>().connect([&](const int& n) {
    seen.push_back(n);
    if (n == 1) {
      events.enqueue(3);
      events.enqueue(other_event{5});
      throw std::runtime_error{"监听失败"};
    }
  });
  auto second = events.sink<other_event>().connect([&](const auto& e) { seen.push_back(e.value); });
  events.enqueue(1);
  events.enqueue(2);
  events.enqueue(other_event{4});
  REQUIRE_THROWS_AS(events.update(), std::runtime_error);
  REQUIRE(events.size() == 4);
  events.update();
  CHECK(seen == caors::containers::vector<int>{1, 2, 3, 4, 5});
  CHECK(events.empty());
  CHECK(first.disconnect());
  CHECK(second.disconnect());
}
#endif

TEST_CASE("events - dispatcher clears queued events without dispatching", "[events]") {
  caors::events::dispatcher dispatcher;
  int total = 0;

  auto add = [&](const value_event& event) { total += event.value; };
  caors::events::connection current = dispatcher.sink<value_event>().connect(add);

  dispatcher.enqueue(value_event{3});
  dispatcher.clear<value_event>();
  dispatcher.update<value_event>();

  CHECK(total == 0);
  CHECK(dispatcher.empty<value_event>());

  dispatcher.enqueue(value_event{4});
  dispatcher.clear();
  dispatcher.update();

  CHECK(total == 0);
  CHECK(dispatcher.empty());

  CHECK(current.disconnect());
}

TEST_CASE("events - dispatcher trigger emits immediately", "[events]") {
  caors::events::dispatcher dispatcher;
  int total = 0;

  auto add = [&](const value_event& event) { total += event.value; };
  caors::events::connection current = dispatcher.sink<value_event>().connect(add);

  dispatcher.trigger(value_event{7});

  CHECK(total == 7);
  CHECK(dispatcher.empty<value_event>());

  CHECK(current.disconnect());
}

TEST_CASE("events - dispatcher uses configured memory resource", "[events]") {
  caors::tracking_resource tracking{&caors::memory::default_resource()};

  {
    caors::events::dispatcher dispatcher{&tracking};
    CHECK(dispatcher.resource() == &tracking);

    auto ignore = [](const value_event&) {};
    caors::events::connection current = dispatcher.sink<value_event>().connect(ignore);
    dispatcher.enqueue(value_event{1});
    dispatcher.update();
    CHECK(current.disconnect());
  }

  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("events - shared declarations belong to their dispatcher", "[events]") {
  using caors::events::dispatcher;
  dispatcher host{nullptr, 1};
  dispatcher other;
  auto shared = host.declare_event<value_event>();
  auto repeated = host.declare_event<value_event>();
  auto foreign = other.bind_event(shared);
  REQUIRE_FALSE(foreign);
  CHECK(foreign.error() == caors::events::event_bind_error::wrong_dispatcher);
  auto first = host.bind_event(shared);
  auto second = host.bind_event(repeated);
  REQUIRE(first);
  REQUIRE(second);
  *first = std::move(*second);
  first->reset();
  int sum = 0;
  auto listener =
      host.sink<value_event>().connect([&](const value_event& event) { sum += event.value; });
  REQUIRE(host.try_enqueue(value_event{7}));
  auto full = host.try_enqueue(value_event{9});
  REQUIRE_FALSE(full);
  CHECK(full.error() == caors::events::enqueue_error::full);
  CHECK(other.empty());
  host.update();
  CHECK(sum == 7);
  CHECK(listener.disconnect());
}
