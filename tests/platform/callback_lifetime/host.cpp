// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/async/runtime.h"
#include "caors/execution/manual_executor.h"
#include "caors/platform/shared_library.h"

#include <iostream>
#include <memory>
#include <utility>

namespace {

// 成员逆序析构，先返回 DLL 完成载荷析构，再在宿主侧释放最后的库句柄。
struct queued_callback {
  caors::platform::shared_library library;
  std::unique_ptr<void, void (*)(void*)> payload;
  void (*run)(void*);

  void operator()() { run(payload.get()); }
};

caors::async::task<void> invoke(queued_callback callback) {
  callback();
  co_return;
}

bool exercise(const char* path, bool cancel) {
  static lifetime_observation observed;
  observed = {};
  caors::execution::manual_executor queue{1, 0};
  caors::async::async_runtime runtime;
  auto library = caors::platform::shared_library::open(path);
  if (!library) {
    return false;
  }
  auto make = library->find_function<make_callback_fn>("make_callback");
  if (!make) {
    return false;
  }
  module_callback callback{};
  make(&observed, &callback);
  if (callback.data == nullptr) {
    return false;
  }
  auto request = runtime.root_scope().spawn(
      invoke(queued_callback{std::move(*library), {callback.data, callback.destroy}, callback.run}),
      caors::execution::executor_ref{queue});
  if (!request || request->ready())
    return false;
  if (cancel && !request->request_cancel())
    return false;
  if (observed.calls != 0 || observed.destructions != 0 || observed.unloads != 0) {
    return false;
  }
  if (queue.poll() != 1) {
    return false;
  }
  if (!request->ready() || !runtime.drained() || request->cancelled() != cancel)
    return false;
  if (!cancel)
    std::move(*request).get();
  return observed.calls == (cancel ? 0 : 1) && observed.destructions == 1 &&
         observed.destructions_at_unload == 1 && observed.unloads == 1;
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2 || !exercise(argv[1], true) || !exercise(argv[1], false)) {
    std::cerr << "任务、载荷析构及动态库卸载顺序异常\n";
    return 1;
  }
  return 0;
}
