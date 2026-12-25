// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "mirror.h"
#include "transforms.h"
#include <caors/execution/manual_executor.h>
#include <caors/integration/background_async.h>
#include <caors/platform/detection.h>
#include <cstdio>
#include <cstdlib>
#if CAORS_PLATFORM_WEB
#include <emscripten.h>
#else
#include <caors/execution/thread_pool.h>
#include <chrono>
#include <thread>
#endif

namespace {
namespace bg = caors::background;
void check(bool ok) {
  if (!ok)
    std::abort();
}
caors::byte_buffer input() {
  caors::byte_buffer data;
  data.push_back(std::byte{1});
  data.push_back(std::byte{2});
  return data;
}
using answer = caors::result<bg::output, bg::failure>;
caors::task<answer> transfer(transforms::service& service) {
  co_return co_await service.submit<transforms::transfer>(input(), {3});
}

#if CAORS_PLATFORM_WEB
// 每个故障实例都同时持有在途和等待项，验证失败后两项各结算一次。
struct fault_case {
  bg::service service;
  unsigned received{};
  bool started{};
  explicit fault_case(const char* path)
      : service(bg::web_backend{.timeout_ms = 2000},
                {bg::describe_module<transforms::module>().operations, "fault", path}, 4096) {}
  bool step() {
    if (!started) {
      if (service.status() != bg::service_status::ready)
        return false;
      for (unsigned i = 0; i < 2; ++i) {
        auto bytes = input();
        check(bool(service.try_submit(transforms::module::key<transforms::invert>(), bytes, {2})));
      }
      started = true;
    }
    service.poll();
    while (auto item = service.try_receive()) {
      check(item->id.sequence == ++received && !item->value &&
            item->value.error().code == bg::compute_errc::worker_lost);
    }
    if (received != 2)
      return false;
    check(service.status() == bg::service_status::unavailable && service.held() == 0);
    return true;
  }
};
#endif
struct session {
  caors::async_runtime runtime;
  caors::manual_executor home{4, 4};
#if CAORS_PLATFORM_WEB
  const bg::backend config = bg::web_backend{.worker_directory = "workers"};
  transforms::service sibling{config, 4096};
  transforms::service root{bg::web_backend{}, 4096};
  transforms::service trailing{bg::web_backend{.worker_directory = "workers/"}, 4096};
  fault_case crash{"fault.js#crash"}, invalid{"fault.js#invalid"}, stalled{"fault.js#stall"};
  // 让真实 Worker 收到另一个模块的预期清单，必须在分派前拒绝。
  bg::service mismatch{config,
                       {bg::describe_module<mirror::module>().operations,
                        bg::describe_module<mirror::module>().manifest,
                        bg::describe_module<transforms::module>().worker},
                       4096};
  bg::service timeout{bg::web_backend{.timeout_ms = 300},
                      {bg::describe_module<transforms::module>().operations, "bad", "fault.js"},
                      4096};
#else
  caors::thread_pool pool{{.worker_count = 1, .queue_capacity = 4}};
  const bg::backend config = bg::native_backend{caors::executor_ref{pool}};
#endif
  transforms::service service{config, 4096};
  mirror::service alternate{config, 4096};
  std::optional<caors::join_handle<answer>> job;
  unsigned phase{};
  bool step() {
#if CAORS_PLATFORM_WEB
    const bool a = crash.step(), b = invalid.step(), c = stalled.step();
    if (!a || !b || !c)
      return false;
    if (!phase) {
      for (auto* other : {&sibling, &root, &trailing}) {
        check(other->status() != bg::service_status::unavailable);
        if (other->status() != bg::service_status::ready)
          return false;
      }
    }
    if (mismatch.status() != bg::service_status::unavailable ||
        timeout.status() != bg::service_status::unavailable)
      return false;
#endif
    check(alternate.status() != bg::service_status::unavailable);
    if (alternate.status() != bg::service_status::ready)
      return false;
    check(service.status() != bg::service_status::unavailable);
    if (service.status() != bg::service_status::ready)
      return false;
    if (!phase) {
#if CAORS_PLATFORM_WEB
      for (auto* other : {&sibling, &root, &trailing}) {
        other->close();
        check(other->drained());
      }
#endif
      auto b = input();
      check(bool(service.try_submit<transforms::invert>(b, {2})));
      auto second = input();
      check(bool(alternate.try_submit<mirror::invert>(second, {2})));
      auto h = runtime.root_scope().spawn(transfer(service), caors::executor_ref{home});
      check(bool(h));
      job.emplace(std::move(*h));
      check(home.poll() == 1);
      phase = 1;
    }
    service.poll();
    home.poll();
    if (phase == 1)
      alternate.poll();
    if (phase == 1 && !job->ready())
      return false;
    if (phase == 1) {
      auto other = alternate.try_receive();
      if (!other)
        return false;
      check(other->value && other->value->view().size() == 1 &&
            other->value->view()[0] == std::byte{7});
      auto received = service.try_receive();
      check(received && received->value && received->value->view()[0] == std::byte{254});
      auto value = std::move(*job).try_get();
      check(value && *value);
      auto view = (**value).view();
      check(view.size() == 3 && view[0] == std::byte{2} && view[1] == std::byte{7} &&
            view[2] == std::byte{1});
      auto b = input();
      check(bool(service.try_submit<transforms::invert>(b, {1})));
      phase = 2;
      return false;
    }
    auto error = service.try_receive();
    if (!error)
      return false;
    auto& result = error->value;
    if (phase == 2)
      check(!result && result.error().domain == 42);
    else if (phase == 3)
      check(!result && result.error().code == bg::compute_errc::invalid_output);
    else if (phase == 4)
      check(!result && result.error().domain == 43);
    else if (phase == 5)
      check(result && result->view().size() == 1 && result->view()[0] == std::byte{1});
    else if (phase == 6)
      check(result && result->view().empty());
    else
      check(result && result->view().size() == 2 && result->view()[0] == std::byte{2});
    error.reset();
    check(!service.held());
    if (phase < 7) {
      constexpr unsigned limits[]{2, 1, 4, 5, 2};
      auto bytes = input();
      check(bool(phase == 6
                     ? service.try_submit<transforms::reverse_bytes>(bytes, {limits[phase - 2]})
                     : service.try_submit<transforms::transfer>(bytes, {limits[phase - 2]})));
      ++phase;
      return false;
    }
    auto last = input();
    check(bool(service.try_submit<transforms::transfer>(last, {3})));
    alternate.close();
    check(alternate.drained());
    service.close();
#if CAORS_PLATFORM_WEB
    check(service.poll() == 1);
#else
    while (!service.drained()) {
      service.poll();
      std::this_thread::yield();
    }
#endif
    check(service.drained() && runtime.drained() && !service.held());
    std::puts("PASS");
    return true;
  }
};
}
int main() {
  static session s;
#if CAORS_PLATFORM_WEB
  emscripten_set_main_loop(
      [] {
        if (s.step())
          emscripten_cancel_main_loop();
      },
      0, 1);
#else
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!s.step()) {
    check(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
#endif
}
