// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/platform/shared_library.h"
#include "caors/tasks/execution_context.h"
#include "caors/tasks/request.h"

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

bool exercise(const char* path, bool cancel) {
  static lifetime_observation observed;
  observed = {};
  caors::tasks::execution_context queue;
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
  auto request = caors::tasks::submit_request(
      queue.get_executor(), caors::tasks::task{queued_callback{
          std::move(*library), {callback.data, callback.destroy}, callback.run}});
  if (request.status() != caors::tasks::request_status::queued ||
      (cancel && (!request.cancel() || !request.done()))) {
    return false;
  }
  if (observed.calls != 0 || observed.destructions != 0 || observed.unloads != 0) {
    return false;
  }
  if (queue.poll() != 1) {
    return false;
  }
  const auto expected = cancel ? caors::tasks::request_status::cancelled
                               : caors::tasks::request_status::completed;
  return request.status() == expected && observed.calls == (cancel ? 0 : 1) &&
         observed.destructions == 1 && observed.destructions_at_unload == 1 && observed.unloads == 1;
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2 || !exercise(argv[1], true) || !exercise(argv[1], false)) {
    std::cerr << "任务、载荷析构及动态库卸载顺序异常\n";
    return 1;
  }
  return 0;
}
