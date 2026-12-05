// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/base/guid.h"
#include "caors/execution/current.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/meta/call/detail/argument_conversion.h"
#include "caors/platform/shared_library.h"
#include "caors/tasks/thread_pool.h"
#include <catch2/catch_all.hpp>
#include <system_error>

TEST_CASE("Web 显式拒绝后台线程和动态加载", "[web]") {
  REQUIRE_FALSE(caors::config::has_background_threads);
  REQUIRE_FALSE(caors::tasks::thread_pool::supported());
  REQUIRE(caors::tasks::thread_pool::default_thread_count() == 0);
  REQUIRE_THROWS_AS(caors::tasks::thread_pool{}, std::system_error);
  auto library = caors::platform::shared_library::open("module.wasm");
  REQUIRE_FALSE(library);
  REQUIRE(library.error() == caors::platform::library_errc::unsupported);
}
TEST_CASE("Web 使用手动执行器排空，创建后台线程池返回不支持", "[web]") {
  using namespace caors::execution;
  REQUIRE_FALSE(thread_pool::supported());
  try {
    thread_pool pool{thread_pool_options{}};
    FAIL("Web 单线程目标创建了后台线程池");
  } catch (const std::system_error& error) {
    CHECK(error.code() == std::errc::operation_not_supported);
  }
  manual_executor main{1, 1};
  auto permit = main.reserve_continuation();
  REQUIRE(permit);
  bool completed = false;
  main.close();
  REQUIRE(permit->try_post(work_item{[&]() noexcept { completed = true; }}));
  CHECK(main.poll() == 1);
  CHECK(completed);
  CHECK(main.state() == executor_state::stopped);
}
TEST_CASE("Web 按轮询预算驱动串行任务及关闭后的续体", "[web]") {
  using namespace caors::execution;
  manual_executor main{1, 1};
  serial_executor serial{executor_ref{main}, 1, 1};
  auto permit = serial.reserve_continuation();
  REQUIRE(permit);
  int calls = 0;
  bool inside_serial{};
  REQUIRE(serial.try_post(work_item{[&]() noexcept {
    inside_serial = current_executor().has_value() && !current_worker();
    calls = 1;
  }}));
  serial.close();
  main.close();
  REQUIRE(permit->try_post(work_item{[&]() noexcept { calls = calls * 10 + 2; }}));
  CHECK(main.poll_n(1) == 1);
  CHECK(inside_serial);
  CHECK_FALSE(current_executor());
  CHECK_FALSE(current_worker());
  CHECK(calls == 1);
  CHECK(serial.state() == executor_state::draining);
  CHECK(main.poll() == 1);
  CHECK(calls == 12);
  CHECK(serial.state() == executor_state::stopped);
}

TEST_CASE("Web 保留浮点文本解析边界", "[web]") {
  long double value = 0;
  REQUIRE(caors::meta::detail::parse_floating_argument("1.25", value));
  REQUIRE(value == 1.25L);
  for (auto invalid : {"", "+1", " 1", "1 ", "nan", "inf", "1junk", "1e99999"}) {
    REQUIRE_FALSE(caors::meta::detail::parse_floating_argument(invalid, value));
  }
}
TEST_CASE("Web GUID 哈希显式折叠位宽", "[web]") {
  auto value = caors::guid::from_bytes(
      caors::guid::byte_array{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
  static_assert(sizeof(std::size_t) == 4);
  REQUIRE(caors::guid_hash{}(value) == 0xb221da7cU);
}
