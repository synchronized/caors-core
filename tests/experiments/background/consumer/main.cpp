// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "service.h"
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
  bool start(unsigned, bytes&) { return true; }
  state poll(unsigned, bytes&) {
    return std::exchange(released, true) ? state::done : state::pending;
  }
};
void races() {
  service<delayed> s;
  bytes a{1}, b{2}, c{3}, large((1u << 20) + 1);
  check(!s.submit(large) && !large.empty());
  auto id = s.submit(a);
  auto next = s.submit(b);
  check(id && next && !s.submit(c) && c[0] == 3);
  check(!s.poll());
  s.cancel(id);
  check(!s.poll() && !s.submit(c));
  s.close();
  auto first = s.poll(), last = s.poll();
  check(first && first->ticket == id && first->status == state::cancelled && first->data.empty());
  check(last && last->ticket == next && last->status == state::cancelled);
  check(!s.poll() && s.drained() && !s.submit(c));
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
    if (stage == 1)
      check(r->status == state::done && r->data == bytes{254, 253, 252});
    else if (stage == 2) {
      check(r->status == state::failed && r->data.empty());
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

int main() {
  races();
#ifdef __EMSCRIPTEN__
  static std::optional<service<web>> s{std::in_place};
  static service<web> incompatible("fault.js#version");
  static service<web> malformed("fault.js");
  static bool started = false, tested = false, finished = false;
  emscripten_set_main_loop(
      [] {
        if (!finished && step(*s)) {
          s.reset();
          finished = true;
        }
        if (!started && malformed.ready()) {
          bytes input{7}, queued{8};
          check(malformed.submit(input) == 1 && malformed.submit(queued) == 2);
          started = true;
        }
        if (auto r = malformed.poll()) {
          check(r->ticket == 1 && r->status == state::failed && r->data.empty());
          auto next = malformed.poll();
          check(next && next->ticket == 2 && next->status == state::failed && malformed.drained());
          tested = true;
        }
        if (finished && tested && incompatible.unavailable()) {
          bytes input{9};
          check(!incompatible.submit(input) && input[0] == 9 && malformed.unavailable());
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
      check(reply->status == state::cancelled && reply->data.empty());
    else
      check(reply->status == state::done && reply->data == bytes{213});
  }
  again.close();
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
