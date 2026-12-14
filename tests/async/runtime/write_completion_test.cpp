// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/core/byte_writer.h"
#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>

#if CAORS_HAS_EXCEPTIONS
namespace {
using namespace caors;

task<std::byte> read_first(shared_operation<shared_byte_buffer> operation) {
  const auto bytes = co_await operation;
  co_return bytes->view().front();
}

// 模拟外部后端。只有生产者持有写入器，等待者只拿到共享完成句柄。
struct pending_read {
  byte_writer writer;
  completion_source<shared_byte_buffer> source;
};

TEST_CASE("撤回等待不释放后端写入区，实际完成后其他等待者仍可读取", "[async][writer]") {
  memory_budget budget{8};
  async_runtime runtime;
  manual_executor queue{2, 2};
  {
    auto pair = make_completion<shared_byte_buffer>(runtime).value();
    pending_read backend{byte_writer::create(8, &budget).value(), std::move(pair.first)};
    auto first = runtime.root_scope().spawn(read_first(pair.second), executor_ref{queue});
    auto second = runtime.root_scope().spawn(read_first(pair.second), executor_ref{queue});
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(queue.poll() == 2);
    REQUIRE(first->request_cancel());
    REQUIRE(queue.poll() == 1);
    CHECK(first->cancelled());
    CHECK_FALSE(pair.second.ready());
    CHECK(budget.used() == 8);
    runtime.close();
    queue.close();
    SECTION("后端仍可写入并交付") {
      backend.writer.writable()[0] = std::byte{42};
      auto done = std::move(backend.writer).finish(1);
      REQUIRE(done);
      REQUIRE(backend.source.try_set_value(std::move(*done)));
      REQUIRE(queue.poll() == 1);
      CHECK(std::move(*second).get() == std::byte{42});
      CHECK(budget.used() == 8);
    }
    SECTION("最后一个等待者撤回后仍等后端确认取消") {
      REQUIRE(second->request_cancel());
      REQUIRE(queue.poll() == 1);
      CHECK(second->cancelled());
      CHECK_FALSE(runtime.drained());
      CHECK(budget.used() == 8);
      CHECK_FALSE(std::move(backend.writer).finish(caors::unexpected{error{errc::cancelled}}));
      REQUIRE(backend.source.try_set_cancelled());
      CHECK(budget.used() == 0);
    }
    CHECK(runtime.drained());
  }
  CHECK(budget.used() == 0);
}
} // namespace
#endif
