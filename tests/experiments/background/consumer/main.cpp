// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "async.h"
#include "service.h"
#include <algorithm>
#include <caors/execution/manual_executor.h>
#include <cstdio>
#include <cstdlib>
#ifdef __EMSCRIPTEN__
#include "web.h"
#else
#include "native.h"
#include <caors/execution/thread_pool.h>
#include <chrono>
#endif
using namespace probe;
void check(bool passed) {
  if (!passed)
    std::abort();
}

// 假后端刻意延迟回执，验证运行中取消后不复用在途写入区。
struct delayed {
  bool released = false;
  bool ready() { return true; }
  bool start(unsigned, unsigned, bytes&, unsigned) { return true; }
  state poll(unsigned, output&, bool) {
    return std::exchange(released, true) ? state::done : state::pending;
  }
};
void races() {
  service<delayed> s;
  bytes a{1}, b{2}, c{3}, large(max_input + 1);
  check(!s.submit(large) && !large.empty());
  s.set_budget(8);
  check(!s.submit(a, {4, 4}) && a[0] == 1 && !s.held());
  check(!s.submit(a, {max_output + 1, 0}) && !s.held());
  auto id = s.submit(a, {3, 2});
  check(id && !s.submit(b, {3, 0}) && b[0] == 2);
  auto next = s.submit(b);
  check(id && next && !s.submit(c) && c[0] == 3);
  check(!s.poll());
  s.cancel(id);
  check(!s.poll() && !s.submit(c));
  s.close();
  auto first = s.poll(), last = s.poll();
  check(first && first->ticket == id && first->status == state::cancelled && first->view().empty());
  check(last && last->ticket == next && last->status == state::cancelled);
  check(!s.poll() && s.drained() && !s.submit(c) && !s.held());
}

template <class Driver> bool step(service<Driver>& s) {
  static unsigned stage = 0;
  if (!stage) {
    if (!s.ready())
      return false;
    bytes a{1, 2, 3}, b{255};
    check(s.submit(a) == 1 && s.submit(b) == 2);
    ++stage;
  }
  if (auto r = s.poll()) {
    check(r->ticket == stage);
    if (stage == 1) {
      check(s.held() == 5);
      s.set_budget(6);
      bytes extra{9};
      check(!s.submit(extra) && extra[0] == 9);
      check(r->status == state::done && std::ranges::equal(r->view(), bytes{254, 253, 252}));
    } else if (stage == 2) {
      check(!s.held());
      check(r->status == state::failed && r->view().empty());
      bytes c{5};
      check(s.submit(c) == 3 && !s.poll());
      s.close();
    } else {
      check(r->status == state::cancelled && s.drained() && !s.poll());
      return true;
    }
    ++stage;
  }
  return false;
}

template <class D> caors::task<answer> run(async_service<D>& backend, unsigned limit) {
  bytes data{0, 7};
  co_return co_await backend.submit(std::move(data), {limit, 32});
}

template <class D> class scenario {
  caors::async_runtime runtime;
  caors::manual_executor home{4, 4};
  async_service<D> backend;
  std::optional<caors::join_handle<answer>> job;
  std::optional<caors::join_handle<answer>> second;
  unsigned phase{};
  bool received{};

public:
  template <class... A> explicit scenario(A&&... args) : backend(std::forward<A>(args)...) {}
  bool tick() {
    if (phase == 4)
      return true;
    if (!backend.ready())
      return false;
    if (!job) {
      auto started = runtime.root_scope().spawn(run(backend, phase == 2   ? 2
                                                             : phase == 3 ? 0
                                                                          : 3),
                                                caors::executor_ref{home});
      check(bool(started));
      job.emplace(std::move(*started));
      check(home.poll() == 1);
      if (phase == 1) {
        // 票号 2 在途，撤销 3 后立即接纳 4。两份生产端不能按票号取模。
        check(!backend.poll());
        bytes b{9, 8};
        check(!backend.try_submit(b, {8}, 99) && b.size() == 2);
        check(backend.try_submit(b, {8}, 7) == 3);
        auto cancelled = backend.cancel(3);
        check(cancelled && cancelled->ticket == 3 && cancelled->status == state::cancelled &&
              !backend.cancel(3) && backend.held() == 37);
        auto other = runtime.root_scope().spawn(run(backend, 4), caors::executor_ref{home});
        check(bool(other));
        second.emplace(std::move(*other));
        check(home.poll() == 1 && backend.held() == 75);
      }
      if (phase == 2) {
        bytes b{9, 8};
        check(backend.try_submit(b, {8}, 7) == 6);
      }
      if (phase == 0) {
        backend.poll();
        check(job->request_cancel() && home.poll() == 1 && job->ready());
        check(!runtime.drained() && !backend.drained() && backend.held() >= 37);
      }
    }
    if (auto polled = backend.poll()) {
      check(phase == 2 && !received && polled->ticket == 6 && polled->status == state::done &&
            std::ranges::equal(polled->view(), bytes{8, 9}) && backend.held() == 8);
      received = true;
    }
    home.poll();
    if (!job->ready() || !backend.drained())
      return false;
    {
      if (phase == 1) {
        check(second->ready() && backend.held() == 7);
        auto other = std::move(*second).try_get();
        check(bool(other));
        auto& value = std::get<response>(*other);
        check(value.ticket == 4 && value.status == state::done && value.view().size() == 3);
        second.reset();
      }
      auto result = std::move(*job).try_get();
      check(bool(result));
      if (phase == 0)
        check(std::get<caors::operation_failure>(*result).code == caors::operation_errc::cancelled);
      else {
        auto& r = std::get<response>(*result);
        if (phase == 1)
          check(r.ticket == 2 && r.status == state::done && backend.held() == 3 &&
                std::ranges::equal(r.view(), bytes{255, 248, 255}));
        if (phase == 2)
          check(received && r.ticket == 5 && r.status == state::failed);
        if (phase == 3)
          check(r.status == state::rejected);
      }
    }
    job.reset();
    check(runtime.drained() && !backend.held());
    if (++phase == 4)
      backend.close();
    return phase == 4;
  }
};

#ifdef __EMSCRIPTEN__
struct fault_case {
  service<web> target;
  bool started{}, done{};
  explicit fault_case(const char* url) : target(url, 350) {}
  void tick() {
    if (done)
      return;
    if (!started && target.ready()) {
      bytes a{7}, b{8};
      check(target.submit(a) == 1 && target.submit(b) == 2);
      started = true;
    }
    if (auto item = target.poll()) {
      check(item->ticket == 1 && item->status == state::failed && item->view().empty());
      auto next = target.poll();
      check(next && next->ticket == 2 && next->status == state::failed);
      check(target.unavailable() && target.drained() && !target.poll() && !target.held());
      done = true;
    }
  }
};
#endif

int main() {
  races();
#ifdef __EMSCRIPTEN__
  static std::optional<service<web>> s{std::in_place};
  static service<web> mismatch("fault.js#manifest");
  static service<web> incompatible("fault.js#version");
  static fault_case malformed("fault.js"), crash("fault.js#crash"), timeout("fault.js#timeout");
  static std::optional<scenario<web>> tasks{std::in_place};
  static bool finished = false;
  emscripten_set_main_loop(
      [] {
        if (!finished && step(*s)) {
          s.reset();
          finished = true;
        }
        malformed.tick();
        crash.tick();
        timeout.tick();
        if (tasks && tasks->tick())
          tasks.reset();
        if (finished && !tasks && malformed.done && crash.done && timeout.done &&
            mismatch.unavailable() && incompatible.unavailable()) {
          bytes input{9};
          check(!incompatible.submit(input) && input[0] == 9);
          emscripten_cancel_main_loop();
          std::puts("PASS");
        }
      },
      0, 1);
#else
  caors::thread_pool pool({.worker_count = 1, .queue_capacity = 2});
  service<native> s{caors::executor_ref{pool}};
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!step(s)) {
    check(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
  // 关闭服务不得关闭宿主线程池。重复竞争撤回与快速完成，按宿主领取时点仲裁。
  service<native> again{caors::executor_ref{pool}};
  for (unsigned i = 1; i <= 128; ++i) {
    bytes data{42};
    check(again.submit(data) == i && !again.poll());
    if (i % 2)
      again.cancel(i);
    std::optional<response> reply;
    while (!(reply = again.poll())) {
      check(std::chrono::steady_clock::now() < deadline);
      std::this_thread::yield();
    }
    check(reply->ticket == i && again.drained() && !again.poll());
    if (i % 2)
      check(reply->status == state::cancelled && reply->view().empty());
    else
      check(reply->status == state::done && std::ranges::equal(reply->view(), bytes{213}));
  }
  check(again.held() == 0);
  bytes payload{42};
  check(again.submit(payload, {8, 32}) && !again.poll());
  std::optional<response> retained;
  while (!(retained = again.poll())) {
    check(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
  again.close();
  check(again.drained() && again.held() == 8);
  std::thread release([value = std::move(*retained)]() mutable {
    check(value.view().size() == 1);
    value = {};
  });
  release.join();
  check(!again.held());
  scenario<native> tasks{caors::executor_ref{pool}};
  while (!tasks.tick()) {
    check(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
  check(pool.join());
  service<native> stopped{caors::executor_ref{pool}};
  bytes input{1};
  auto ticket = stopped.submit(input);
  auto failed = stopped.poll();
  check(ticket && failed && failed->ticket == ticket && failed->status == state::failed &&
        stopped.drained());
  std::puts("PASS");
#endif
}
