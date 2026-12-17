// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"
#include "caors/memory/memory_tag.h"
#include <catch2/catch_all.hpp>
#include <cstring>

#if CAORS_HAS_BACKGROUND_THREADS
#include "caors/execution/thread_pool.h"
#include <thread>
#endif

namespace {
using namespace caors;

// 每个用例在该资源上最多保有一个帧，线程池测试在 join 后读取释放记录。
struct frame_probe final : caors::memory_resource {
  void* block{};
  std::size_t size{}, alignment{}, releases{};
  bool matched{};
  int fill = -1;
#if CAORS_HAS_BACKGROUND_THREADS
  std::thread::id released_on{};
#endif

  void* do_allocate(std::size_t bytes, std::size_t align) override {
    block = std::pmr::new_delete_resource()->allocate(bytes, align);
    if (fill >= 0)
      std::memset(block, fill, bytes);
    size = bytes;
    alignment = align;
    return block;
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t align) override {
    matched = block == ptr && size == bytes && alignment == align;
    ++releases;
#if CAORS_HAS_BACKGROUND_THREADS
    released_on = std::this_thread::get_id();
#endif
    std::pmr::new_delete_resource()->deallocate(block, size, alignment);
    block = nullptr;
  }
  bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }
};

task<void> ordinary(caors::memory_resource&) { co_return; }
task<int> read(frame_resource, shared_operation<int> input) { co_return *(co_await input); }

TEST_CASE("普通资源参数保留业务用途，未提交的任务归还默认帧存储", "[p05][frame]") {
  frame_probe business_memory;
  // 间接调用使测试能够观察实际的堆分配，避免内联时省略整个帧。
  auto* volatile create = &ordinary;
  const auto before = caors::statistics({});
  {
    auto pending = create(business_memory);
    const auto held = caors::statistics({});
    CHECK(held.allocation_count == before.allocation_count + 1);
    CHECK(held.live_bytes > before.live_bytes);
    CHECK(business_memory.block == nullptr);
  }
  const auto after = caors::statistics({});
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(after.deallocation_count == before.deallocation_count + 1);
}

TEST_CASE("共享等待的帧由显式资源持有，正常或取消均在句柄之前释放", "[p05][frame]") {
  frame_probe frames;
  async_runtime rt;
  manual_executor home{1};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  auto* volatile create = &read;
  auto pending = create(frames, pair->second);
  REQUIRE(frames.block);
  auto h = rt.root_scope().spawn(std::move(pending), executor_ref{home});
  REQUIRE(h);
  REQUIRE(home.poll() == 1);
  CHECK(frames.releases == 0);
  SECTION("正常恢复") {
    REQUIRE(pair->first.try_set_value(42));
    REQUIRE(home.poll() == 1);
    REQUIRE(h->ready());
    CHECK(frames.releases == 1);
    CHECK(std::move(*h).get() == 42);
  }
#if CAORS_HAS_EXCEPTIONS
  SECTION("挂起后取消") {
    REQUIRE(h->request_cancel());
    REQUIRE(home.poll() == 1);
    REQUIRE(h->cancelled());
    CHECK(frames.releases == 1);
    CHECK_THROWS_AS(std::move(*h).get(), operation_cancelled);
    REQUIRE(pair->first.try_set_cancelled());
  }
#endif
  CHECK(frames.releases == 1);
  CHECK(frames.matched);
  CHECK(rt.drained());
  home.close();
  CHECK(home.state() == executor_state::stopped);
}

#if CAORS_HAS_EXCEPTIONS
struct frame_parameter {
  const frame_probe& frames;
  const bool& fail;
  frame_parameter(const frame_probe& frames, const bool& fail) : frames(frames), fail(fail) {}
  frame_parameter(const frame_parameter&) = default;
  frame_parameter(frame_parameter&& other) : frame_parameter(other) {
    if (fail && frames.block)
      throw std::runtime_error("parameter move");
  }
};
task<void> with_parameter(frame_resource, frame_parameter) { co_return; }

TEST_CASE("创建帧后移动参数失败仍向原资源归还整块存储", "[p05][frame]") {
  frame_probe frames;
  // 帧参数构造失败时，释放不能依赖分配器返回的原始字节。
  frames.fill = GENERATE(0, 255);
  CAPTURE(frames.fill);
  bool fail = false;
  frame_parameter arg{frames, fail};
  auto* volatile create = &with_parameter;
  {
    auto pending = create(frames, arg);
    REQUIRE(frames.block);
  }
  REQUIRE(frames.releases == 1);
  fail = true;
  CHECK_THROWS_AS(create(frames, arg), std::runtime_error);
  CHECK(frames.block == nullptr);
  CHECK(frames.releases == 2);
  CHECK(frames.matched);
}
TEST_CASE("创建帧失败时调用点收到 bad_alloc，作用域与执行器都未接纳", "[p05][frame]") {
  async_runtime rt;
  manual_executor home{1};
  auto pair = make_completion<int>(rt);
  REQUIRE(pair);
  auto* volatile create = &read;
  CHECK_THROWS_AS(rt.root_scope().spawn(create(*std::pmr::null_memory_resource(), pair->second),
                                        executor_ref{home}),
                  std::bad_alloc);
  CHECK(rt.active_operations() == 1);
  CHECK(home.poll() == 0);
  home.close();
  CHECK(home.state() == executor_state::stopped);
  REQUIRE(pair->first.try_set_value(42));
  CHECK(rt.drained());
}
#endif

struct alignas(64) aligned_result {
  int value;
};
task<aligned_result> aligned_child() {
  if (!(co_await yield{}))
    co_return aligned_result{-1};
  co_return aligned_result{41};
}
task<aligned_result> aligned_parent() {
  auto child = co_await aligned_child();
  co_return aligned_result{child.value + 1};
}

TEST_CASE("过对齐的父子协程挂起后可以取得彼此的 promise 和返回值", "[p05][frame]") {
  async_runtime rt;
  manual_executor home{1, 1};
  auto h = rt.root_scope().spawn(aligned_parent(), executor_ref{home});
  REQUIRE(h);
  REQUIRE(home.poll() == 1);
  REQUIRE_FALSE(h->ready());
  REQUIRE(home.poll() == 1);
  REQUIRE(h->ready());
  CHECK(std::move(*h).get().value == 42);
  CHECK(rt.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
struct script {
  task<aligned_result> run(frame_resource, int value) const { co_return aligned_result{value}; }
};
TEST_CASE("成员协程的过对齐结果使用指定帧资源，可由工作线程归还", "[p05][frame]") {
  frame_probe frames;
  script actor;
  async_runtime rt;
  thread_pool pool{{.worker_count = 1, .queue_capacity = 1}};
  auto volatile create = &script::run;
  auto pending = (actor.*create)(frames, 42);
  REQUIRE(frames.block);
  CHECK(frames.alignment >= alignof(aligned_result));
  auto h = rt.root_scope().spawn(std::move(pending), executor_ref{pool});
  REQUIRE(h);
  REQUIRE(pool.join());
  REQUIRE(h->ready());
  CHECK(std::move(*h).get().value == 42);
  CHECK(frames.releases == 1);
  CHECK(frames.matched);
  CHECK(frames.released_on != std::this_thread::get_id());
}
#endif
} // namespace
