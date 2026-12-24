// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/background_async.h"
#include <catch2/catch_all.hpp>
#include <thread>

namespace {
namespace bg = caors::background;
using answer = caors::result<bg::output, bg::failure>;
constexpr bg::operation ops[]{{{1, 1},
                               64,
                               64,
                               [](std::span<const std::byte> in, std::span<std::byte> out) noexcept
                                   -> caors::result<std::size_t, std::uint32_t> {
                                 out[0] = in[0];
                                 return 1;
                               }}};
caors::byte_buffer data() {
  caors::byte_buffer input;
  input.push_back(std::byte{42});
  return input;
}

caors::task<answer> run(bg::service& service, unsigned version = 1) {
  co_return co_await bg::submit(service, {1, version}, data(), {4});
}

constexpr bg::operation owned_ops[]{bg::operation::owned(
    {1, 1}, 64, 64,
    [](std::span<const std::byte> in,
       std::size_t) noexcept -> caors::result<bg::owned_bytes, std::uint32_t> {
      return bg::owned_bytes::adopt(
          caors::make_unique<std::byte>(&caors::default_resource(), in[0]), 1, 1);
    })};

struct context {
  caors::manual_executor worker{4}, home;
  caors::async_runtime runtime;
  bg::service service;
  explicit context(std::span<const bg::operation> table = ops, std::size_t slots = 8)
      : home{8, slots}, service(caors::executor_ref{worker}, table, 1024) {}

  auto launch(unsigned version = 1) {
    auto started = runtime.root_scope().spawn(run(service, version), caors::executor_ref{home});
    REQUIRE(started);
    REQUIRE(home.poll() == 1);
    return std::move(*started);
  }
  void finish() {
    std::thread thread([&] { worker.poll(); });
    thread.join();
    REQUIRE(service.poll() == 1);
    home.poll();
  }
};

TEST_CASE("独占结果通过协程交付，最后一个所有者释放预算", "[background_async]") {
  context c{owned_ops};
  {
    auto job = c.launch();
    c.finish();
    auto result = std::move(job).try_get();
    REQUIRE(result);
    REQUIRE(*result);
    CHECK((**result).view().front() == std::byte{42});
    CHECK(c.service.held() == 4);
  }
  CHECK(c.service.held() == 0);
}

TEST_CASE("续体不足或撤回只结束观察，已接纳的独占操作仍结算一次", "[background_async]") {
  static unsigned calls, releases;
  constexpr bg::operation counted[]{bg::operation::owned(
      {1, 1}, 64, 64,
      [](std::span<const std::byte> in,
         std::size_t) noexcept -> caors::result<bg::owned_bytes, std::uint32_t> {
        ++calls;
        auto byte = std::make_unique<std::byte>(in.front());
        caors::unique_ptr<std::byte> data{byte.release(), {nullptr, [](void*, void* p) noexcept {
                                                             ++releases;
                                                             delete static_cast<std::byte*>(p);
                                                           }}};
        return bg::owned_bytes::adopt(std::move(data), 1, 1);
      })};
  for (unsigned slots : {0u, 4u}) {
    CAPTURE(slots);
    calls = releases = 0;
    context c{counted, slots};
    auto job = c.launch();
    if (slots)
      REQUIRE(job.request_cancel());
    c.home.poll();
    auto result = std::move(job).try_get();
    REQUIRE(result);
    REQUIRE_FALSE(*result);
    CHECK(std::get<caors::operation_failure>(result->error()).code ==
          (slots ? caors::operation_errc::cancelled : caors::operation_errc::no_permit));
    CHECK(calls == 0);
    CHECK_FALSE(c.runtime.drained());
    CHECK(c.service.held() > 0);
    c.finish();
    CHECK(calls == 1);
    CHECK(releases == 1);
    CHECK(c.runtime.drained());
    CHECK(c.service.held() == 0);
    CHECK_FALSE(c.service.try_receive());
    CHECK(c.service.poll() == 0);
  }
}

TEST_CASE("协程撤回等待后实际结算才归还工作额度", "[background_async]") {
  context c;
  auto job = c.launch();
  REQUIRE(job.request_cancel());
  REQUIRE(c.home.poll() == 1);
  auto result = std::move(job).try_get();
  REQUIRE(result);
  REQUIRE_FALSE(*result);
  CHECK(std::get<caors::operation_failure>(result->error()).code ==
        caors::operation_errc::cancelled);
  CHECK_FALSE(c.runtime.drained());
  CHECK(c.service.held() > 0);
  c.finish();
  CHECK(c.runtime.drained());
  CHECK(c.service.held() == 0);
  CHECK_FALSE(c.service.try_receive());
}

TEST_CASE("轮询完成未领取时允许协程接纳，出口相互独立", "[background_async]") {
  context c;
  for (int i = 0; i < 2; i++) {
    auto input = data();
    REQUIRE(c.service.try_submit({1, 1}, input, {4}));
    c.finish();
  }
  auto job = c.launch();
  c.finish();
  auto result = std::move(job).try_get();
  REQUIRE(result);
  REQUIRE(*result);
  CHECK((**result).view().front() == std::byte{42});
  CHECK(c.service.try_receive());
  CHECK(c.service.try_receive());
  CHECK_FALSE(c.service.try_receive());
  CHECK(c.service.held() == 4);
}

TEST_CASE("关闭兑现排队及在途生产端，未接纳时返回原始拒绝", "[background_async]") {
  context c;
  auto rejected = c.launch(2);
  c.home.poll();
  auto result = std::move(rejected).try_get();
  REQUIRE(result);
  REQUIRE_FALSE(*result);
  CHECK(std::get<bg::submit_error>(result->error()) == bg::submit_error::unknown_operation);
  auto first = c.launch();
  auto second = c.launch();
  c.service.close();
  CHECK(c.service.poll() == 1);
  c.home.poll();
  CHECK(second.ready());
  CHECK_FALSE(first.ready());
  c.finish();
  for (auto* job : {&first, &second}) {
    auto value = std::move(*job).try_get();
    REQUIRE(value);
    REQUIRE_FALSE(*value);
    CHECK(std::get<bg::compute_error>(value->error()).code == bg::compute_errc::cancelled);
  }
  CHECK(c.runtime.drained());
  CHECK(c.service.drained());
  CHECK(c.service.held() == 0);
}
}
