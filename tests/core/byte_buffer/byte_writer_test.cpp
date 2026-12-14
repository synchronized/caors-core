// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_writer.h"
#include "caors/memory/memory_tag.h"

#include <catch2/catch_all.hpp>
#include <limits>
#include <type_traits>

namespace {
using namespace caors;

static_assert(!std::is_copy_constructible_v<byte_writer>);
static_assert(!std::is_copy_assignable_v<byte_writer>);
static_assert(std::is_nothrow_move_constructible_v<byte_writer>);
static_assert(std::is_nothrow_move_assignable_v<byte_writer>);

TEST_CASE("写入器只发布完成前缀，完成时不再请求长期堆分配", "[core][writer]") {
  memory_budget budget{8};
  auto writer = byte_writer::create(8, &budget).value();
  auto output = writer.writable();
  REQUIRE(output.size() == 8);
  output[0] = std::byte{42};
  output[2] = std::byte{99};
  auto pending = std::move(writer).finish(caors::unexpected{error{errc::pending}});
  REQUIRE_FALSE(pending);
  CHECK(pending.error() == error{errc::pending});
  CHECK(writer.writable().data() == output.data());
  CHECK(budget.used() == 8);
  budget.set_limit(0);
  const auto before = statistics(memory_tag{}).allocation_count;
  auto completed = std::move(writer).finish(2);
  const auto after = statistics(memory_tag{}).allocation_count;
  REQUIRE(completed);
  CHECK(after == before);
  CHECK(writer.writable().empty());
  CHECK_FALSE(std::move(writer).finish(1));
  REQUIRE(completed->view().size() == 2);
  CHECK(completed->view().data() == output.data());
  CHECK(completed->view()[0] == std::byte{42});
  CHECK(completed->view()[1] == std::byte{});
  CHECK_FALSE(completed->slice(2, 1));
  auto last = completed->slice(1, 1).value();
  *completed = {};
  CHECK(budget.used() == 8);
  last = {};
  CHECK(budget.used() == 0);
}

TEST_CASE("写入器失败、取消或完成长度越界均丢弃整块", "[core][writer]") {
  memory_budget budget{8};
  auto writer = byte_writer::create(8, &budget).value();
  writer.writable().front() = std::byte{1};
  SECTION("报告越界") {
    auto failed = std::move(writer).finish(9);
    REQUIRE_FALSE(failed);
    CHECK(failed.error() == error{errc::invalid_argument});
  }
  SECTION("后端失败或已确认取消") {
    const auto reason = GENERATE(errc::backend_failure, errc::cancelled);
    auto failed = std::move(writer).finish(caors::unexpected{error{reason}});
    REQUIRE_FALSE(failed);
    CHECK(failed.error() == error{reason});
  }
  SECTION("空完成不保留容量") {
    auto empty = std::move(writer).finish(0);
    REQUIRE(empty);
    CHECK(empty->view().data() == nullptr);
  }
  CHECK(budget.used() == 0);
  CHECK_FALSE(std::move(writer).finish(0));
}

TEST_CASE("创建写入器时检查长度与预算，移动和放弃只释放一次", "[core][writer]") {
  memory_budget budget{8};
  auto oversize = byte_writer::create((std::numeric_limits<std::size_t>::max)(), &budget);
  REQUIRE_FALSE(oversize);
  CHECK(oversize.error() == error{errc::invalid_argument});
  {
    auto source = byte_writer::create(5, &budget).value();
    auto target = byte_writer::create(3, &budget).value();
    auto refused = byte_writer::create(1, &budget);
    REQUIRE_FALSE(refused);
    CHECK(refused.error() == error{errc::out_of_memory});
    auto empty = byte_writer::create(0, &budget).value();
    CHECK(empty.writable().empty());
    CHECK(std::move(empty).finish(0));
    CHECK(budget.used() == 8);
    target = std::move(source);
    CHECK(source.writable().empty());
    CHECK_FALSE(std::move(source).finish(0));
    CHECK(target.writable().size() == 5);
    CHECK(budget.used() == 5);
  }
  CHECK(budget.used() == 0);
}
} // namespace
