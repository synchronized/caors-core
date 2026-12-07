// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/integration/memory_containers.h"
#include "caors/memory/debug_tools.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <string_view>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#endif

namespace {
using namespace caors;

// 在输出分配时改变源表，以确定的顺序覆盖两次遍历间发生的增长。
class growing_output final : public memory::memory_resource {
public:
  memory::debug_tracking_resource source;
  std::size_t grow = 0;
  bool fail = false;
  ~growing_output() {
    for (std::size_t i = 0; i < used_; ++i)
      source.deallocate(blocks_[i], 1, 8);
  }

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override {
#if CAORS_HAS_EXCEPTIONS
    if (fail)
      throw std::bad_alloc{};
#endif
    if (grow && used_ < blocks_.size()) {
      --grow;
      blocks_[used_++] = source.allocate_debug(1, 8, "new");
    }
    return memory::default_resource().allocate(size, alignment);
  }
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) override {
    memory::default_resource().deallocate(ptr, size, alignment);
  }
  bool do_is_equal(const memory::memory_resource& other) const noexcept override {
    return this == &other;
  }
  std::array<void*, 32> blocks_{};
  std::size_t used_ = 0;
};

TEST_CASE("采集容量在锁外增长，忙碌或分配失败时保留上一份记录") {
  growing_output output;
  integration::live_allocation_snapshot snapshot{output};
  REQUIRE(snapshot.refresh(output.source));
  char label[] = "level";
  auto* first = output.source.allocate_debug(8, 8, label);
  output.grow = 1;
  REQUIRE(snapshot.refresh(output.source));
  const auto original = snapshot.records();
  REQUIRE(original.size() == 2);
  label[0] = 'X';
  output.source.deallocate(first, 8, 8);
  output.grow = 32;
  CHECK_FALSE(snapshot.refresh(output.source));
  CHECK(snapshot.records().data() == original.data());
#if CAORS_HAS_EXCEPTIONS
  output.fail = true;
  CHECK_THROWS_AS(snapshot.refresh(output.source), std::bad_alloc);
  output.fail = false;
  CHECK(snapshot.records().data() == original.data());
#endif
  bool kept_label = false;
  for (const auto& record : original)
    kept_label |= std::string_view{record.label} == "level";
  CHECK(kept_label);
  output.grow = 0;
  REQUIRE(snapshot.refresh(output.source));
  CHECK(snapshot.records().size() == output.source.live_allocation_count());
}

TEST_CASE("快照拥有源码位置文本并保留空标签的区别") {
  memory::debug_tracking_resource source;
  integration::live_allocation_snapshot snapshot{memory::default_resource()};
  char empty[] = "";
  auto* p = source.allocate_debug(8, 8, empty);
  std::array<memory::memory_debug_record, 1> raw;
  REQUIRE(source.copy_live_allocations(raw) == raw.size());
  REQUIRE(snapshot.refresh(source));
  integration::live_allocation_snapshot moved{std::move(snapshot)};
  REQUIRE(moved.records().size() == 1);
  const auto& row = moved.records().front();
  CHECK(row.label != nullptr);
  CHECK(row.label != raw[0].label);
  CHECK(row.file_name != raw[0].file_name);
  CHECK(row.function_name != raw[0].function_name);
  REQUIRE(row.file_name);
  REQUIRE(row.function_name);
  CHECK(std::string_view{row.file_name} == raw[0].file_name);
  CHECK(std::string_view{row.function_name} == raw[0].function_name);
  CHECK(row.line == raw[0].line);
  source.deallocate(p, 8, 8);
  auto* unnamed = source.allocate(8, 8);
  REQUIRE(moved.refresh(source));
  REQUIRE(moved.records().size() == 1);
  CHECK(moved.records().front().label == nullptr);
  source.deallocate(unnamed, 8, 8);
}

TEST_CASE("底层容量不足时保留缓冲，旧收集入口同样支持重入输出资源") {
  growing_output output;
  auto* p = output.source.allocate_debug(8, 8, "first");
  auto* q = output.source.allocate_debug(8, 8, "second");
  std::array<memory::memory_debug_record, 1> small{};
  CHECK(output.source.copy_live_allocations(small) == 2);
  CHECK(small[0].ptr == nullptr);
  output.grow = 1;
  CHECK(memory::collect_live_allocations(output.source, &output).size() == 3);
  output.source.deallocate(p, 8, 8);
  output.source.deallocate(q, 8, 8);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("并发归还动态标签后成功快照仍可独立读取") {
  memory::debug_tracking_resource source;
  auto* base = source.allocate_debug(4, 8, "base");
  integration::live_allocation_snapshot snapshot{memory::default_resource()};
  std::jthread worker{[&](std::stop_token stop) {
    while (!stop.stop_requested()) {
      char text[] = "worker";
      auto* p = source.allocate_debug(8, 8, text);
      source.deallocate(p, 8, 8);
    }
  }};
  for (unsigned i = 0; i < 100; ++i) {
    if (!snapshot.refresh(source))
      continue;
    for (const auto& record : snapshot.records())
      CHECK(std::string_view{record.label} == (record.size == 4 ? "base" : "worker"));
  }
  worker.request_stop();
  worker.join();
  source.deallocate(base, 4, 8);
  REQUIRE(snapshot.refresh(source));
  CHECK(snapshot.records().empty());
}
#endif
} // namespace
