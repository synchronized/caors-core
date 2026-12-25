// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/execution/manual_executor.h>
#include <caors/jobs/scheduler.h>
#include <caors/profiling/profiling.h>

#include <caors/platform/config.h>
#include <caors/platform/shared_library.h>

#include <chrono>
#include <string_view>
#include <thread>

int main(int argc, char** argv) {
  using namespace caors;
  using namespace caors::jobs;
  const bool capture = argc > 1 && std::string_view{argv[1]} == "capture";
  // 仅手动采集时给外部工具留出连接时间。
  if (capture)
    std::this_thread::sleep_for(std::chrono::seconds{3});
  CAORS_PROFILE_THREAD("host");
  int count = 0;
  job_graph_builder builder;
  for (int i = 0; i < 3; ++i)
    builder.add([&](job_context&) noexcept { ++count; });
  auto graph = std::move(builder).build().value();
  manual_executor backend{8, 8};
  scheduler manual{manual_drive};
  auto shared = scheduler::with_drivers(driver_executor_ref{backend}, {8, 2, 2}).value();
  {
    CAORS_PROFILE_SCOPE("host.manual");
    auto run = manual.submit(graph).value();
    if (manual.pump(run, 3).value() != 3 || count != 3)
      return 1;
    CAORS_PROFILE_MESSAGE("manual done");
    CAORS_PROFILE_PLOT("host.nodes", count);
  }
  CAORS_PROFILE_FRAME_MARK();
  {
    CAORS_PROFILE_SCOPE("host.shared");
    auto run = shared->submit(graph).value();
    while (!shared->drained())
      if (!backend.poll())
        return 2;
    if (run.status() != job_status::succeeded || count != 6)
      return 3;
    CAORS_PROFILE_PLOT("host.nodes", count);
  }
  CAORS_PROFILE_FRAME_MARK();
  if (!backend.try_post(work_item{[]() noexcept {}}) || backend.poll() != 1)
    return 4;
#if CAORS_HAS_DYNAMIC_LIBRARIES
  if (argc > 2) {
    auto plugin = shared_library::open(argv[2]);
    if (!plugin)
      return 5;
    {
      auto invoke = plugin->find_function<int (*)()>("sample_entry");
      CAORS_PROFILE_SCOPE("host.plugin");
      if (!invoke || invoke() != 42)
        return 6;
    }
    if (!plugin->close())
      return 7;
  }
  std::thread worker{[] {
    CAORS_PROFILE_THREAD("sample.worker");
    CAORS_PROFILE_SCOPE("host.worker");
  }};
  worker.join();
#endif
  backend.close();
  backend.poll();
  // 采集工具异步拉取区间与源码位置，测试宿主在 DLL 卸载前留出传输窗口。
  if (capture)
    std::this_thread::sleep_for(std::chrono::seconds{1});
  return 0;
}
