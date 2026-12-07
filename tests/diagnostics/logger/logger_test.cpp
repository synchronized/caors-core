// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/diagnostics/log_buffer.h"
#include "caors/memory/heap/memory_tag.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace caors::diagnostics;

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
  const auto before = caors::memory::statistics({}).allocation_count;
  log.write(log_level::error, "frame", format);
  receiver sink{[](const log_record&) {}};
  log.set_sink(&sink, log_level::warning);
  log.write(log_level::info, "frame", format);
  log.set_sink(nullptr);
  log.write(log_level::error, "frame", format);
  const auto after = caors::memory::statistics({}).allocation_count;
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

#if !defined(__EMSCRIPTEN__)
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
