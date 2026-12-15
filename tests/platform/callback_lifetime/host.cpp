// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/async/runtime.h"
#include "caors/core/diagnostic_report.h"
#include "caors/diagnostics/log_buffer.h"
#include "caors/diagnostics/log_route.h"
#include "caors/execution/manual_executor.h"
#include "caors/memory/tracking.h"
#include "caors/platform/shared_library.h"

#include <iostream>
#include <memory>
#include <utility>

namespace {

// 成员逆序析构，先返回 DLL 完成载荷析构，再在宿主侧释放最后的库句柄。
struct queued_callback {
  caors::shared_library library;
  std::unique_ptr<void, void (*)(void*)> payload;
  void (*run)(void*);

  void operator()() { run(payload.get()); }
};

caors::task<void> invoke(queued_callback callback) {
  callback();
  co_return;
}

bool exercise(const char* path, bool cancel) {
  static lifetime_observation observed;
  observed = {};
  caors::manual_executor queue{1, 0};
  caors::async_runtime runtime;
  auto library = caors::shared_library::open(path);
  if (!library) {
    return false;
  }
  auto make = library->find_function<make_callback_fn>("make_callback");
  if (!make) {
    return false;
  }
#if !defined(CAORS_STATIC_DEFINE)
  // 跨库移交依赖统一运行时的对象只在宿主与模块共用动态库时验证。
  auto populate = library->find_function<populate_fn>("populate");
  if (!populate)
    return false;
  int destroyed = 0;
  caors::tracking_resource resource;
  {
    caors::erased_storage storage{resource};
    caors::owned_object<object_view> owner;
    populate(&storage, &owner, &destroyed);
    if (!owner || owner->value != 42 || !storage.data() || resource.statistics().bytes_in_use == 0)
      return false;
    auto moved = std::move(storage);
    moved.reset();
  }
  if (destroyed != 2 || resource.statistics().bytes_in_use != 0)
    return false;
#endif
  auto category = library->find_function<category_fn>("get_category");
  if (!category)
    return false;
  caors::diagnostic_report report;
  {
    const caors::error borrowed{std::error_code{7, *category()}};
    if (!borrowed.failed() || borrowed.ok() || borrowed.code().category() != *category() ||
        !report.append(borrowed))
      return false;
  }
  module_callback callback{};
  make(&observed, &callback);
  if (callback.data == nullptr) {
    return false;
  }
  auto request = runtime.root_scope().spawn(
      invoke(queued_callback{std::move(*library), {callback.data, callback.destroy}, callback.run}),
      caors::executor_ref{queue});
  if (!request || request->ready())
    return false;
  if (cancel && !request->request_cancel())
    return false;
  if (observed.calls != 0 || observed.destructions != 0 || observed.unloads != 0) {
    return false;
  }
#if !defined(CAORS_STATIC_DEFINE)
  using namespace caors;
  auto records = std::make_shared<log_buffer>(1, 2048);
  auto route = std::make_shared<log_route>(records);
  set_default_log_route(route);
#endif
  const auto count = queue.poll();
#if !defined(CAORS_STATIC_DEFINE)
  set_default_log_route({});
  if (!route->close())
    return false;
  route.reset();
#endif
  if (count != 1) {
    return false;
  }
  if (!request->ready() || !runtime.drained() || request->cancelled() != cancel)
    return false;
  if (!cancel)
    std::move(*request).get();
  if (observed.unloads != 1)
    return false;
#if !defined(CAORS_STATIC_DEFINE)
  // 插件已卸载，接收端只能读取宿主缓冲中拥有的字段。
  struct reader final : log_sink {
    bool ok{};
    void write(const log_record& record) override {
      ok = record.channel == "module.callback" && record.text == "module text" &&
           record.category == "payload" && record.source == "fixture" &&
           record.context.trace == 3 && record.result_value == 7 &&
           record.result_category == "fixture" && record.site.file == "module.cpp" &&
           !record.site.function.empty() && record.site.line != 0;
    }
  } receiver;
  const auto mark = records->close();
  if (mark != (cancel ? 0U : 1U) || records->drain(receiver) != mark || receiver.ok == cancel ||
      !records->flushed(mark))
    return false;
#endif
  const auto saved = report.at(0);
  return observed.calls == (cancel ? 0 : 1) && observed.destructions == 1 &&
         observed.destructions_at_unload == 1 && saved && saved->value == 7 &&
         saved->category == "fixture" && saved->message == "module failure 7";
}

} // namespace

int main(int argc, char** argv) {
  if (argc != 2 || !exercise(argv[1], true) || !exercise(argv[1], false)) {
    std::cerr << "任务、载荷析构及动态库卸载顺序异常\n";
    return 1;
  }
  return 0;
}
