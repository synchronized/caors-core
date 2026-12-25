// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/diagnostics/log_buffer.h"
#include "caors/diagnostics/log_route.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace caors;

template <class F> struct receiver final : log_sink {
  explicit receiver(F fn) : fn(std::move(fn)) {}
  void write(const log_record& r) override { fn(r); }
  F fn;
};
} // namespace

TEST_CASE("diagnostics - disabled and filtered logs skip formatting and allocation") {
  logger log;
  int formatted = 0;
  auto format = [&] {
    ++formatted;
    return "tick";
  };
  const auto before = caors::statistics({}).allocation_count;
  log.write(log_level::error, "frame", format);
  receiver sink{[](const log_record&) {}};
  log.set_sink(&sink, log_level::warning);
  log.write(log_level::info, "frame", format);
  log.set_sink(nullptr);
  log.write(log_level::error, "frame", format);
  const auto after = caors::statistics({}).allocation_count;
  CHECK(formatted == 0);
  CHECK(after == before);
}

TEST_CASE("diagnostics - bounded records own text and retain producer metadata") {
  caors::tracking_resource storage;
  log_buffer buffer{2, 16, &storage};
  logger log;
  log.set_sink(&buffer);
  const auto allocations = storage.statistics().allocation_count;
  auto begin = std::chrono::steady_clock::now();
  std::string category = "game";
  std::string text = "one!";
  log.write(log_level::info, category, [&] { return std::string_view{text}; });
  category[0] = 's';
  text[0] = 't';
  log.write(log_level::info, category, [] { return "12345"; }); // 单条超过 8 字节。
  log.write(log_level::error, category, [&] { return std::string_view{text}; });
  log.write(log_level::error, "", [] { return ""; }); // 已满。
  CHECK(buffer.dropped() == 2);
  const auto end = std::chrono::steady_clock::now();
  std::size_t seen = 0;
  receiver sink{[&](const log_record& record) {
    CHECK(record.category == (seen == 0 ? "game" : "same"));
    CHECK(record.text == (seen == 0 ? "one!" : "tne!"));
    CHECK(record.thread == std::this_thread::get_id());
    CHECK(record.timestamp >= begin);
    CHECK(record.timestamp <= end);
    CHECK(record.level == (seen == 0 ? log_level::info : log_level::error));
    ++seen;
  }};
  CHECK(buffer.drain(sink) == 2);
  CHECK(seen == 2);
  CHECK(buffer.drain(sink) == 0);
  CHECK(storage.statistics().allocation_count == allocations);
}

TEST_CASE("diagnostics - recursion uses the sink domain and restores it after delivery") {
  logger a, alias, b;
  int deliveries = 0;
  auto text = [] { return "x"; };
  receiver second{[&](const log_record&) {
    ++deliveries;
    alias.write(log_level::info, "", text);
  }};
  receiver first{[&](const log_record&) {
    ++deliveries;
    b.write(log_level::info, "", text);
  }};
  a.set_sink(&first);
  alias.set_sink(&first);
  b.set_sink(&second);
  a.write(log_level::info, "", text);
  a.write(log_level::info, "", text);
  CHECK(deliveries == 4);
  CHECK(alias.reentrant() == 2);
  log_buffer buffer{1, 0};
  a.set_sink(&buffer);
  a.write(log_level::info, "", [] { return ""; });
  receiver feedback{[&](const log_record&) { a.write(log_level::info, "", text); }};
  CHECK(buffer.drain(feedback) == 1);
  CHECK(a.reentrant() == 1);
  CHECK(buffer.drain(feedback) == 0);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("diagnostics - callback failures do not escape or lose following records") {
  logger log;
  receiver broken{[](const log_record&) { throw std::runtime_error("sink"); }};
  log.set_sink(&broken);
  log.write(log_level::error, "", []() -> std::string_view { throw std::runtime_error("format"); });
  log.write(log_level::error, "", [] { return "x"; });
  CHECK(log.failures() == 2);
  log_buffer buffer{2, 2};
  log.set_sink(&buffer);
  log.write(log_level::error, "", [] { return "a"; });
  log.write(log_level::error, "", [] { return "b"; });
  int seen = 0;
  receiver flaky{[&](const log_record& record) {
    if (seen++ == 0)
      throw std::runtime_error("first");
    CHECK(record.text == "b");
  }};
  CHECK(buffer.drain(flaky) == 2);
  CHECK(buffer.failures() == 1);
  CHECK(seen == 2);
}
#endif

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("diagnostics - concurrent producers account for every attempted record") {
  logger log;
  log_buffer buffer{256, 512};
  log.set_sink(&buffer);
  auto produce = [&] {
    for (int i = 0; i < 100; ++i)
      log.write(log_level::info, "", [] { return "x"; });
  };
  std::thread one{produce}, two{produce};
  produce();
  one.join();
  two.join();
  std::size_t seen = 0;
  receiver sink{[&](const log_record& record) {
    CHECK(record.text == "x");
    ++seen;
  }};
  const auto drained = buffer.drain(sink);
  CHECK(drained == seen);
  CHECK(seen + buffer.dropped() == 300);
}
TEST_CASE("diagnostics - producer can publish while consumer is inside a sink") {
  logger log;
  log_buffer buffer{3, 30};
  log.set_sink(&buffer);
  log.write(log_level::info, "", [] { return "first"; });
  std::thread::id worker;
  receiver during{[&](const log_record& first) {
    std::thread writer{[&] {
      worker = std::this_thread::get_id();
      log.write(log_level::info, "", [] { return "worker"; });
    }};
    writer.join();
    CHECK(first.text == "first");
  }};
  REQUIRE(buffer.drain(during) == 1);
  receiver next{[&](const log_record& record) {
    CHECK(record.thread == worker);
    CHECK(record.text == "worker");
  }};
  CHECK(buffer.drain(next) == 1);
  CHECK(buffer.dropped() == 0);
}
#endif

namespace {
constexpr log_emitter network{"net.http.client"};
struct route_reset {
  ~route_reset() { set_default_log_route({}); }
};
}

TEST_CASE("静态入口跟随默认路由，绑定入口保留频道和旧目标，按最长分段过滤",
          "[diagnostics][route]") {
  route_reset reset;
  auto old = std::make_shared<log_buffer>(3, 96);
  auto next = std::make_shared<log_buffer>(2, 64);
  auto first = std::make_shared<log_route>(
      old, log_level::error,
      caors::vector<channel_filter>{{"net", log_level::warning}, {"net.http", log_level::info}});
  auto second = std::make_shared<log_route>(next);
  CHECK_FALSE(first->enabled("net.http2", log_level::info));
  CHECK_FALSE(first->enabled("network", log_level::warning));
  CHECK(first->enabled("net.http.client", log_level::info));
  set_default_log_route(first);
  std::string dynamic = "net.http.client";
  bound_logger bound{dynamic, first};
  dynamic.clear();
  int called = 0;
  auto format = [&] {
    ++called;
    return "x";
  };
  network.write({log_level::debug, "net.http"}, format);
  network.format({log_level::debug, "net.http"}, [&](int) { return format(); }, 1);
  CHECK(called == 0);
  network.write({log_level::info, "a"}, [&] {
    set_default_log_route(second);
    return "old";
  });
  network.write({log_level::info, "a"}, format);
  bound.write({log_level::info, "a"}, format);
  bound.format({log_level::info, "a"}, [](int n) { return std::to_string(n); }, 42);
  CHECK(old->flush() == 3);
  CHECK(next->flush() == 1);
  CHECK(first->close());
  bound.write({log_level::error, "a"}, format);
  first.reset();
  bound.write({log_level::error, "a"}, format);
  second.reset();
  network.write({log_level::error, "a"}, format);
  CHECK(called == 2);
}

TEST_CASE("结构化日志复制字段、保留 UTF-8 码点并区分接纳和回调完成", "[diagnostics][route]") {
  caors::tracking_resource storage;
  const auto result = caors::error{caors::errc::invalid_argument};
  std::string name = result.code().category().name();
  log_buffer buffer{1, 3 + name.size() + 4, log_overflow::truncate_utf8, &storage};
  auto allocations = storage.statistics().allocation_count;
  logger log;
  log.set_sink(&buffer);
  std::string channel = "a", source = "b", category = "c", message = "好世界";
  log.write(log_message{log_level::error, category, source, {42, 17}, result}, channel,
            [&] { return std::string_view{message}; });
  channel[0] = source[0] = category[0] = message[0] = 'z';
  auto mark = buffer.flush();
  REQUIRE(mark == 1);
  CHECK(buffer.truncated() == 1);
  CHECK_FALSE(buffer.flushed(mark));
  log.write(log_level::info, "", [] { return ""; });
  CHECK(buffer.dropped(log_drop::full) == 1);
  receiver sink{[&](const log_record& record) {
    CHECK_FALSE(buffer.flushed(mark));
    CHECK(record.channel == "a");
    CHECK(record.source == "b");
    CHECK(record.category == "c");
    CHECK(record.text == "好");
    CHECK(record.truncated);
    CHECK(record.result_category == name);
    CHECK(record.result_value == result.code().value());
    CHECK(record.context.trace == 42);
    CHECK(record.context.span == 17);
    CHECK(record.sequence == 1);
  }};
  CHECK(buffer.drain(sink) == 1);
  CHECK(buffer.flushed(mark));
  log.write(log_level::info, "", [] { return "\x80"; });
  CHECK(buffer.dropped(log_drop::invalid_utf8) == 1);
  log.write(log_level::info, "", [] { return "final"; });
  auto end = buffer.close();
  CHECK(end == 2);
  log.write(log_level::info, "", [] { return ""; });
  CHECK(buffer.dropped(log_drop::closed) == 1);
  receiver last{[](const log_record& r) { CHECK(r.text == "final"); }};
  CHECK(buffer.drain(last) == 1);
  CHECK(buffer.flushed(end));
  CHECK(buffer.dropped() == 3);
  CHECK(storage.statistics().allocation_count == allocations);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("并发关闭不等待在途回调，替换不销毁其接收端", "[diagnostics][route]") {
  route_reset reset;
  std::atomic<bool> entered{}, resume{};
  auto callback = [&](const log_record&) {
    entered.store(true);
    while (!resume.load())
      std::this_thread::yield();
  };
  auto sink = std::make_shared<receiver<decltype(callback)>>(callback);
  std::weak_ptr<log_sink> observer = sink;
  auto route = std::make_shared<log_route>(std::move(sink));
  set_default_log_route(route);
  std::thread producer{[] { network.write({log_level::info, ""}, [] { return "start"; }); }};
  while (!entered.load())
    std::this_thread::yield();
  auto closed = route->close();
  set_default_log_route({});
  route.reset();
  const auto retained = !observer.expired();
  resume.store(true);
  producer.join();
  CHECK_FALSE(closed);
  CHECK(retained);
  CHECK(observer.expired());
}
#endif

TEST_CASE("级别快捷方法共享频道筛选、调用位置和关闭语义", "[diagnostics][route]") {
  route_reset reset;
  static constexpr caors::logger frame{"render.frame"};
  static constexpr log_emitter light{"render.frame"};
  auto buffer = std::make_shared<log_buffer>(8, 16384);
  auto route = std::make_shared<log_route>(buffer, log_level::info);
  set_default_log_route(route);
  bound_logger bound{"render.frame", route};
  REQUIRE(frame.enabled(log_level::info));
  CHECK_FALSE(light.enabled(log_level::debug));
  CHECK(bound.enabled(log_level::error));
  int calls = 0;
  frame.debug_lazy([&] {
    ++calls;
    return "never";
  });
  light.trace("skip");
  const auto line = __LINE__ + 1U;
  frame.info("frame {{}} {} {} {}", 42, true, 1.25);
  bound.format({log_level::warning, "gpu"}, "{} ms", 2);
  light.error_lazy([&] {
    ++calls;
    return std::string{"failed"};
  });
  frame.critical("stop");
  bound.write(log_level::info, "{}", 'x');
  REQUIRE(route->close());
  CHECK_FALSE(frame.enabled(log_level::info));
  CHECK_FALSE(bound.enabled(log_level::info));
  bound.info_lazy([&] {
    ++calls;
    return "closed";
  });
  CHECK(calls == 1);
  std::size_t seen = 0;
  receiver sink{[&](const log_record& r) {
    CHECK(r.channel == "render.frame");
    CHECK(r.site.file == "logger_test.cpp");
    CHECK_FALSE(r.site.function.empty());
    switch (seen++) {
    case 0:
      CHECK(r.site.line == line);
      CHECK(r.text == "frame {} 42 true 1.25");
      break;
    case 1:
      CHECK(r.category == "gpu");
      CHECK(r.text == "2 ms");
      break;
    case 2:
      CHECK(r.level == log_level::error);
      CHECK(r.text == "failed");
      break;
    case 3:
      CHECK(r.level == log_level::fatal);
      break;
    case 4:
      CHECK(r.text == "x");
      break;
    default:
      FAIL("多余日志");
    }
  }};
  CHECK(buffer->drain(sink) == 5);
  CHECK(seen == 5);
}

TEST_CASE("完整消息与旧式回调共用同步入口，保留调用者的结构化文本") {
  caors::logger direct;
  int count = 0;
  receiver sink{[&](const log_record& r) {
    CHECK(r.category == "asset");
    CHECK(r.text == "unformatted {}");
    ++count;
  }};
  direct.set_sink(&sink);
  direct.write({.level = log_level::info, .category = "asset", .text = "unformatted {}"});
  direct.write(log_level::info, "asset", [] { return "unformatted {}"; });
  CHECK(count == 2);
}
