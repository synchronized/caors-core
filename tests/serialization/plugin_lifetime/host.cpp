// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/execution/thread_pool.h"
#include "caors/platform/shared_library.h"
#include "caors/serialization/native.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <semaphore>
#include <utility>

namespace {
using namespace caors;
namespace ser = caors::serialization;

struct load_trace {
  explicit load_trace(int expected) : expected_score(expected) {}
  int expected_score;
  std::binary_semaphore entered{0};
  std::binary_semaphore resume{0};
  std::atomic<int> events{};
  std::atomic<bool> valid{true};

  static void notify(void* context, load_event event, int score) noexcept {
    auto& trace = *static_cast<load_trace*>(context);
    if (trace.events.fetch_add(1) != static_cast<int>(event))
      trace.valid = false;
    if ((event == load_event::setter_finished || event == load_event::object_destroyed) &&
        score != trace.expected_score)
      trace.valid = false;
    if (event == load_event::entered) {
      trace.entered.release();
      trace.resume.acquire();
    }
  }
};

bool schedule_load(execution::thread_pool& pool, decltype(&register_save) setup, load_trace& trace,
                   bool reject, bool& result_matches) {
  meta::registry_builder types;
  if (!setup(types, {&trace, &load_trace::notify})) {
    std::cerr << "插件类型登记失败\n";
    return false;
  }
  auto registry = types.build();
  if (!registry) {
    std::cerr << "冻结注册代失败\n";
    return false;
  }
  const auto player = registry->resolve(save_guid);
  ser::plan_set_builder builder{*registry};
  if (builder.add_root(player, ser::plan_operation::restore_into))
    return false;
  auto plans = builder.build();
  if (!plans) {
    std::cerr << "冻结读档计划失败：" << plans.error().cause.code().message() << '\n';
    return false;
  }

  // 函数返回后，任务独占最后一份计划集。单个 plan 与 type 都借用这一代。
  return bool(pool.try_post(
      execution::work_item{[owner = std::move(*plans), player, reject, &result_matches]() noexcept {
        auto plan = owner.find(player);
        if (plan) {
          auto target = meta::any::default_construct(player);
          const auto input = reject ? R"({"score":-1})" : R"({"score":42})";
          auto result = ser::json::restore_into(*plan, target.borrow(), input);
          result_matches = reject ? !result && result.error().cause == ser::errc::invalid_field &&
                                        result.error().path.size() == 1 &&
                                        result.error().path.front() == "score"
                                  : bool(result);
        }
      }}));
}

bool exercise(const char* path, bool reject) {
  load_trace trace{reject ? 0 : 42};
  auto library = platform::shared_library::open(path);
  if (!library)
    return false;
  auto setup = library->find_function<decltype(&register_save)>("register_save");
  bool result_matches = false;
  execution::thread_pool pool{{.worker_count = 1, .queue_capacity = 2}};
  if (!setup || !schedule_load(pool, setup, trace, reject, result_matches))
    return false;
  const bool entered = trace.entered.try_acquire_for(std::chrono::seconds(5));
  pool.close();
  const auto late = pool.try_post(execution::work_item{[]() noexcept {}});
  const bool draining = pool.state() == execution::executor_state::draining && trace.events == 1;
  trace.resume.release();
  const bool joined = pool.join();
  if (!entered || !draining || late || late.error() != execution::submit_error::closed || !joined ||
      !result_matches || !trace.valid || trace.events != 4) {
    std::cerr << "进入回调=" << entered << " 排空中=" << draining << " 已等待=" << joined
              << " 读档结果符合预期=" << result_matches << " 顺序正确=" << trace.valid.load()
              << " 已观察事件数=" << trace.events.load() << '\n';
    return false;
  }
  return library->close() && trace.valid && trace.events == 5;
}
} // namespace

int main(int argc, char** argv) {
  if (argc == 2 && exercise(argv[1], false) && exercise(argv[1], true))
    return 0;
  std::cerr << "插件读档、排空或析构与卸载顺序异常\n";
  return 1;
}
