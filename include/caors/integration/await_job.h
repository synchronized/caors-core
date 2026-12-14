// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/completion.h"
#include "caors/jobs/scheduler.h"

namespace caors::integration {
/** @brief 在当前运行时观察图的实际终态；撤回等待不会取消图。 */
inline caors::task<jobs::job_status> await_job(jobs::job_run run) {
  auto& runtime = co_await caors::this_coro::runtime{};
  auto pair = caors::make_completion<jobs::job_status>(runtime);
  if (!pair)
    caors::detail::raise(std::runtime_error{"cannot admit job completion"});
  run.on_complete(caors::unique_function<void(jobs::job_status) noexcept>{
      [source = std::move(pair->first)](jobs::job_status status) noexcept {
        source.try_set_value(status);
      }});
  co_return *(co_await pair->second);
}
} // namespace caors::integration
