// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/identity/guid.h"
#include "caors/execution/current.h"
#include "caors/execution/manual_executor.h"
#include "caors/execution/serial_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/execution/timer_service.h"
#include "caors/meta/detail/call/argument_conversion.h"
#include "caors/platform/secure_random.h"
#include "caors/platform/shared_library.h"
#include <array>
#include <emscripten.h>
#include <catch2/catch_all.hpp>
#include <system_error>

TEST_CASE("Web 显式拒绝后台线程和动态加载", "[web]") {
  REQUIRE_FALSE(caors::config::has_background_threads);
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

TEST_CASE("Web 分批投递到期定时任务，回调由目标执行器驱动", "[web]") {
  using namespace caors::execution;
  manual_executor main{0, 4};
  timer_service timers{4};
  using clock = timer_service::clock;
  int sequence{};
  auto schedule = [&](clock::time_point deadline, int digit) {
    return timers.schedule_at(deadline, executor_ref{main}, work_item{[&, digit]() noexcept {
      sequence = 10 * sequence + digit;
    }});
  };
  const auto now = clock::now();
  auto second = schedule(now, 2);
  auto future = schedule(now + std::chrono::hours{1}, 4);
  auto first = schedule(now - std::chrono::milliseconds{1}, 1);
  auto third = schedule(now, 3);
  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(third);
  REQUIRE(future);
  main.close();
  CHECK(timers.poll(0) == 0);
  CHECK(timers.poll(1) == 1);
  CHECK_FALSE(timers.cancel(*first));
  CHECK(sequence == 0);
  CHECK(main.poll() == 1);
  CHECK(sequence == 1);
  CHECK(timers.poll() == 2);
  CHECK(timers.poll() == 0);
  CHECK(main.poll() == 2);
  CHECK(sequence == 123);
  CHECK(timers.cancel(*future));
  CHECK(main.state() == executor_state::stopped);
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

TEST_CASE("Web 宿主取熵报错时丢弃部分写入的标识", "[web]") {
  struct restore_crypto {
    ~restore_crypto() {
      EM_ASM({ delete globalThis.crypto.getRandomValues; });
    }
  };
  // 在实例上临时遮蔽原型方法，作用域结束后恢复宿主实现。
  REQUIRE(EM_ASM_INT({ return !Object.hasOwn(globalThis.crypto, "getRandomValues"); }));
  const restore_crypto restore;
  EM_ASM({
    Object.defineProperty(globalThis.crypto, "getRandomValues", {
      configurable: true, value: function(view) {
        view[0] = 17;
        throw new Error("P19");
      }
    });
  });
  std::array<std::byte, 16> bytes{};
  auto status = caors::platform::secure_random(bytes);
  REQUIRE_FALSE(status);
  CHECK(status.error() == std::errc::io_error);
  CHECK(bytes.front() == std::byte{17});
  auto id = caors::identity::guid::v4();
  REQUIRE_FALSE(id);
  CHECK(id.error().code() == status.error());
  }
