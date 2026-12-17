// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <coroutine>
#include <cstdio>
#if defined(CAORS_FORCE_DISABLE_EXCEPTIONS) || (!defined(__cpp_exceptions) && !defined(_CPPUNWIND))
int main() {
  std::puts("CAORS_NO_EXCEPTIONS");
  return 77;
}
#else
#include <cstring>
#include <new>
#include <stdexcept>

// 独立于 CAORS 和测试框架，观察编译器在协程形参初始化失败时是否调用释放函数。
namespace {
void* block;
int allocations, releases, moves, fill;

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
      std::memset(block, fill, n);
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

int check(int pattern) {
  allocations = releases = moves = 0;
  fill = pattern;
  // 间接调用避免内联消除分配。先验证正常销毁，再让移动构造抛异常。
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
    std::printf("fill=%d allocations=%d moves=%d releases=%d live=%d\n", fill, allocations, moves,
                releases, block != nullptr);
    if (allocations == 2 && releases == 1 && block) {
      std::puts("CAORS_FRAME_LEAK");
      return 1;
    }
    return allocations == 2 && releases == 2 && !block ? 0 : 4;
  }
}
} // namespace

int main() {
  if (const int result = check(0))
    return result;
  if (const int result = check(255))
    return result;
  std::puts("CAORS_CHECK_PASSED");
  return 0;
}
#endif
