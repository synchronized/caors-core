// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../failing_resource.h"
#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"

#include <catch2/catch_all.hpp>
#include <memory>
#include <optional>
#include <variant>

#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace request_tests {
namespace device {
using namespace caors;
struct handle {
  int& destroyed;
  explicit handle(int& count) : destroyed(count) {}
  ~handle() { ++destroyed; }
};
struct domain_error {
  int diagnostic;
};
using payload = std::unique_ptr<handle>;
using response = result<payload, domain_error>;
using answer = std::variant<submit_error, operation_failure, domain_error, payload>;

struct backend {
  scope* owner{};
  int calls{}, resumed{}, destroyed{};
  std::optional<completion_source<response>> pending;
  payload data;
  bool complete() { return pending->try_set_value(response{std::move(data)}); }
};
struct request {
  backend& target;
  payload data;
  bool immediate;
  explicit request(backend& b, bool now = false)
      : target(b), data(std::make_unique<handle>(b.destroyed)), immediate(now) {}
};

task<answer> caors_as_task(scope& owner, request input) {
  auto& b = input.target;
  ++b.calls;
  b.owner = &owner;
  auto pair = make_unique_completion<response>(owner);
  if (!pair)
    co_return pair.error();
  b.pending.emplace(std::move(pair->first));
  b.data = std::move(input.data);
  if (input.immediate)
    b.complete();
  auto result = co_await std::move(pair->second).observe();
  if (!result)
    co_return result.error();
  if (!*result)
    co_return result->error();
  co_return std::move(**result);
}

struct unadapted {};
std::suspend_never operator co_await(unadapted) noexcept { return {}; }
struct wrong {};
struct borrowed {};
struct copyable {};
task<void> caors_as_task(scope&, copyable);
struct proxy {
  operator task<int>();
};
proxy caors_as_task(scope&, wrong);
task<int>& caors_as_task(scope&, borrowed);

template <class R>
concept accepted = requires(task<>::promise_type& promise, R&& input) {
  promise.await_transform(std::forward<R>(input));
};
static_assert(accepted<request> && !accepted<request&> && !accepted<const request>);
static_assert(accepted<copyable> && !accepted<copyable&> && !accepted<const copyable&>);
static_assert(!accepted<unadapted> && !accepted<wrong> && !accepted<borrowed>);
static_assert(accepted<task<int>> && accepted<caors::yield> && accepted<shared_operation<int>&>);

task<answer> nested(backend& b) {
  request input{b};
  auto result = co_await std::move(input);
  ++b.resumed;
  co_return result;
}
task<answer> run(backend& b) { co_return co_await nested(b); }
task<answer> immediate(backend& b) { co_return co_await request{b, true}; }
} // namespace device

using namespace caors;
TEST_CASE("临时请求同步完成不占用续体许可", "[async][request]") {
  device::backend b;
  async_runtime runtime;
  manual_executor home{1, 0};
  {
    auto job = runtime.root_scope().spawn(device::immediate(b), executor_ref{home}).value();
    REQUIRE(home.poll() == 1);
    REQUIRE(job.ready());
    auto result = std::move(job).get();
    REQUIRE(std::get<device::payload>(result));
    CHECK(b.destroyed == 0);
    CHECK(b.calls == 1);
  }
  CHECK(b.destroyed == 1);
  CHECK(runtime.drained());
}

TEST_CASE("嵌套请求跟随子作用域，跨执行器完成只回投一次", "[async][request]") {
  device::backend b;
  async_runtime runtime;
  auto group = runtime.root_scope().make_child();
  manual_executor home{1, 1}, remote{1, 0};
  auto job = group.spawn(device::run(b), executor_ref{home}).value();
  REQUIRE(home.poll() == 1);
  CHECK(b.owner == &group);
  CHECK(group.active_operations() == 2);
  CHECK_FALSE(home.reserve_continuation());
  group.close();
  SECTION("完成先于取消") {
    REQUIRE(remote.try_post(work_item{[&]() noexcept { (void)b.complete(); }}));
    REQUIRE(remote.poll() == 1);
    CHECK_FALSE(job.ready());
    CHECK_FALSE(b.pending->try_set_cancelled());
    REQUIRE(job.request_cancel());
    REQUIRE(home.poll() == 1);
    auto result = std::move(job).get();
    CHECK(std::get<device::payload>(result) != nullptr);
  }
  SECTION("取消先于完成") {
    REQUIRE(job.request_cancel());
    REQUIRE(home.poll() == 1);
    auto result = std::move(job).get();
    CHECK(std::get<operation_failure>(result).code == operation_errc::cancelled);
    CHECK(group.active_operations() == 1);
    CHECK_FALSE(runtime.drained());
    CHECK(b.destroyed == 0);
    REQUIRE(b.complete());
  }
  SECTION("领域诊断") {
    REQUIRE(
        b.pending->try_set_value(device::response{caors::unexpected{device::domain_error{87}}}));
    b.data.reset();
    REQUIRE(home.poll() == 1);
    CHECK(std::get<device::domain_error>(std::move(job).get()).diagnostic == 87);
  }
  CHECK(b.calls == 1);
  CHECK(b.resumed == 1);
  CHECK(b.destroyed == 1);
  CHECK(home.poll() == 0);
  CHECK(home.reserve_continuation());
  CHECK(group.empty());
  CHECK(runtime.drained());
}

TEST_CASE("请求接纳与等待失败分别保留原因", "[async][request]") {
  device::backend b;
  tests::failing_resource resource;
  manual_executor home{1, 0};
  const bool full = GENERATE(true, false);
  async_runtime runtime{{.resource = resource, .max_active_operations = full ? 1u : 2u}};
  auto group = runtime.root_scope().make_child();
  auto job = group.spawn(device::run(b), executor_ref{home}).value();
  if (full) {
    REQUIRE(home.poll() == 1);
    CHECK(std::get<submit_error>(std::move(job).get()) == submit_error::full);
  } else {
    SECTION("接纳后关闭") {
      group.close();
      REQUIRE(home.poll() == 1);
      CHECK(std::get<submit_error>(std::move(job).get()) == submit_error::closed);
    }
    SECTION("无续体许可") {
      REQUIRE(home.poll() == 1);
      auto result = std::move(job).get();
      auto failure = std::get<operation_failure>(result);
      CHECK(failure.code == operation_errc::no_permit);
      CHECK(failure.submission == submit_error::full);
      CHECK(group.active_operations() == 1);
      REQUIRE(b.complete());
    }
#if CAORS_HAS_EXCEPTIONS
    SECTION("登记分配失败") {
      resource.fail_at = resource.allocations + 1;
      REQUIRE(home.poll() == 1);
      REQUIRE_THROWS_AS(std::move(job).get(), std::bad_alloc);
    }
#endif
  }
  CHECK(b.calls == 1);
  CHECK(b.destroyed == 1);
  CHECK(group.empty());
  CHECK(runtime.drained());
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("外部完成与取消竞争只交付一次", "[async][request]") {
  async_runtime runtime;
  manual_executor home{1, 1};
  for (int i = 0; i < 32; ++i) {
    CAPTURE(i);
    device::backend b;
    auto job = runtime.root_scope().spawn(device::run(b), executor_ref{home}).value();
    REQUIRE(home.poll() == 1);
    REQUIRE(b.pending);
    REQUIRE(b.data);
    const auto* original = b.data.get();
    CHECK_FALSE(home.reserve_continuation());
    bool completed{};
    std::barrier gate{2};
    std::thread producer{[&] {
      gate.arrive_and_wait();
      completed = b.complete();
    }};
    gate.arrive_and_wait();
    (void)job.request_cancel();
    producer.join();
    // 等待者取消不撤销生产者，完成权只可消费一次。
    CHECK(completed);
    CHECK_FALSE(b.pending->try_set_cancelled());
    CHECK_FALSE(job.ready());
    REQUIRE(home.poll() == 1);
    REQUIRE(job.ready());
    {
      auto result = std::move(job).get();
      if (auto* failure = std::get_if<operation_failure>(&result)) {
        CHECK(failure->code == operation_errc::cancelled);
      } else {
        REQUIRE(std::holds_alternative<device::payload>(result));
        CHECK(std::get<device::payload>(result).get() == original);
        CHECK(b.destroyed == 0);
      }
    }
    CHECK(home.poll() == 0);
    CHECK(b.calls == 1);
    CHECK(b.resumed == 1);
    CHECK(b.destroyed == 1);
    CHECK(runtime.drained());
    CHECK(home.reserve_continuation());
  }
}
#endif
} // namespace request_tests
