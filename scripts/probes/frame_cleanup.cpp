// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>

namespace {
void* block;
int allocations, releases, moves;

struct resource {};
struct parameter {
  bool fail;
  explicit parameter(bool fail) : fail(fail) {}
  parameter(const parameter&) = default;
  parameter(parameter&& arg) : parameter(arg) {
    ++moves;
    if (fail && block)
      throw std::runtime_error("move");
  }
};

struct task {
  struct promise_type {
    template <class... Args> static void* operator new(std::size_t n, const Args&...) {
      ++allocations;
      block = ::operator new(n);
      if (auto* fill = std::getenv("FRAME_FILL"))
        std::memset(block, std::atoi(fill), n);
      return block;
    }
    static void operator delete(void* ptr) noexcept {
      if (ptr != block)
        std::terminate();
      ++releases;
      ::operator delete(ptr);
      block = nullptr;
    }
    task get_return_object() noexcept {
      return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() noexcept {}
    void unhandled_exception() noexcept { std::terminate(); }
  };
  std::coroutine_handle<promise_type> handle;
  ~task() { handle.destroy(); }
};

task create(resource, parameter) { co_return; }
} // namespace

int main() {
  auto* volatile call = &create;
  parameter arg{false};
  {
    auto pending = call({}, arg);
  }
  if (allocations != 1 || releases != 1 || block)
    return 2;
  arg.fail = true;
  try {
    auto pending = call({}, arg);
    return 3;
  } catch (const std::runtime_error&) {
    std::printf("allocations=%d moves=%d releases=%d live=%d\n", allocations, moves, releases,
                block != nullptr);
    return allocations == 2 && releases == 2 && !block ? 0 : 1;
  }
}
