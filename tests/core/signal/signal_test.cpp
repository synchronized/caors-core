// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/connection.h"
#include "caors/core/delegate.h"
#include "caors/core/signal.h"
#include "caors/core/sink.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>
#include <memory>
#include <stdexcept>

namespace {

void add_one(int& value) { ++value; }

struct counter {
  void add(int value) { total += value; }

  int total = 0;
};

} // namespace

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("core - nested emit compacts disconnected slots after a listener throws", "[core]") {
  caors::tracking_resource tracking;
  caors::core::signal<void(bool)> signal{&tracking};
  caors::core::connection current;
  auto listener = [&](bool nested) {
    if (!nested) {
      signal.emit(true);
      return;
    }
    REQUIRE(current.disconnect());
    throw std::runtime_error("listener failed");
  };

  current = signal.connect(listener);
  const auto connected_bytes = tracking.statistics().bytes_in_use;
  for (int i = 0; i < 8; ++i) {
    REQUIRE_THROWS_AS(signal.emit(false), std::runtime_error);
    REQUIRE(signal.empty());
    current = signal.connect(listener);
  }
  CHECK(tracking.statistics().bytes_in_use == connected_bytes);
}
#endif

TEST_CASE("core - signal emits listeners in connection order", "[core]") {
  caors::core::signal<void(int&)> value_changed;
  int value = 0;

  auto multiply = [](int& current) { current *= 2; };

  caors::core::connection first = value_changed.connect<&add_one>();
  caors::core::connection second = value_changed.connect(multiply);

  value_changed.emit(value);

  CHECK(value == 2);
  CHECK(value_changed.size() == 2);

  REQUIRE(first.disconnect());
  value_changed.emit(value);

  CHECK(value == 4);
  CHECK(value_changed.size() == 1);

  REQUIRE(second.disconnect());
  CHECK(value_changed.empty());
}

TEST_CASE("core - signal can connect member functions", "[core]") {
  caors::core::signal<void(int)> value_changed;
  counter target{};

  caors::core::connection current = value_changed.connect<&counter::add>(&target);

  value_changed(3);
  value_changed(4);

  CHECK(target.total == 7);
  CHECK(current.disconnect());
}

TEST_CASE("core - scoped connection disconnects on scope exit", "[core]") {
  caors::core::signal<void(int)> value_changed;
  int total = 0;
  auto add = [&](int value) { total += value; };

  {
    caors::core::scoped_connection scoped{value_changed.connect(add)};
    value_changed.emit(5);
  }

  value_changed.emit(5);

  CHECK(total == 5);
  CHECK(value_changed.empty());
}

TEST_CASE("core - scoped connection release keeps listener connected", "[core]") {
  caors::core::signal<void(int)> value_changed;
  int total = 0;
  auto add = [&](int value) { total += value; };
  caors::core::connection released;

  {
    caors::core::scoped_connection scoped{value_changed.connect(add)};
    released = scoped.release();
  }

  value_changed.emit(5);

  CHECK(total == 5);
  CHECK(value_changed.size() == 1);
  REQUIRE(released.disconnect());
  CHECK(value_changed.empty());
}

TEST_CASE("core - signal defers disconnect cleanup while emitting", "[core]") {
  caors::core::signal<void()> changed;
  int first_count = 0;
  int second_count = 0;
  caors::core::connection first;

  auto disconnect_self = [&]() {
    ++first_count;
    CHECK(first.disconnect());
  };
  auto second = [&]() { ++second_count; };

  first = changed.connect(disconnect_self);
  caors::core::connection second_connection = changed.connect(second);

  changed.emit();
  changed.emit();

  CHECK(first_count == 1);
  CHECK(second_count == 2);
  CHECK(changed.size() == 1);

  CHECK(second_connection.disconnect());
}

TEST_CASE("Core 信号在嵌套广播中看到新增订阅并保留正在执行的目标", "[core]") {
  caors::core::signal<void(bool)> signal;
  int nested_calls = 0;
  int late_calls = 0;
  const void* active_member = nullptr;
  auto first = signal.connect([&, state = std::make_unique<int>(41)](bool nested) mutable {
    if (nested) {
      CHECK(active_member == std::addressof(state));
      ++nested_calls;
      ++*state;
      return;
    }
    active_member = std::addressof(state);
    for (int i = 0; i < 64; ++i) {
      (void)signal.connect([&](bool) { ++late_calls; });
    }
    signal.emit(true);
    CHECK(active_member == std::addressof(state));
    CHECK(*state == 42);
  });
  signal.emit(false);
  CHECK(nested_calls == 1);
  CHECK(late_calls == 64);
  CHECK(first.disconnect());
}

TEST_CASE("信号销毁后连接可晚于信号资源释放", "[core]") {
  caors::core::connection manual;
  caors::core::scoped_connection scoped;
  {
    caors::tracking_resource resource;
    {
      caors::core::signal<void()> signal(&resource);
      manual = signal.connect([] {});
      scoped.reset(signal.connect([] {}));
      CHECK(manual);
      CHECK(scoped);
    }
    CHECK(resource.statistics().bytes_in_use == 0);
  }
  CHECK_FALSE(manual);
  CHECK_FALSE(scoped);
  CHECK_FALSE(manual.disconnect());
  CHECK_FALSE(scoped.disconnect());
}

TEST_CASE("Core 信号复制左值并允许显式借用同一个函数对象", "[core]") {
  struct listener {
    int calls = 0;
    void operator()() { ++calls; }
  } source;
  caors::core::signal<void()> signal;
  auto owned = signal.connect(source);
  caors::core::delegate<void()> borrowed;
  borrowed.connect(source);
  auto external = signal.connect(borrowed);
  signal.emit();
  CHECK(source.calls == 1);
  signal.disconnect_all();
  signal.emit();
  CHECK(source.calls == 1);
  CHECK_FALSE(owned.disconnect());
  CHECK_FALSE(external.disconnect());
}

TEST_CASE("core - sink connects without exposing emit", "[core]") {
  caors::core::signal<void(int)> changed;
  caors::core::sink<void(int)> listeners{changed};
  int total = 0;

  auto add = [&](int value) { total += value; };
  caors::core::connection current = listeners.connect(add);

  changed.emit(3);

  CHECK(total == 3);
  CHECK(listeners.size() == 1);

  REQUIRE(listeners.disconnect(current));
  changed.emit(3);

  CHECK(total == 3);
  CHECK(listeners.empty());
}
