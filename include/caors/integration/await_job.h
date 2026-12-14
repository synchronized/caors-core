// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/completion.h"
#include "caors/jobs/scheduler.h"

#include <variant>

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

/** @brief 非抛出观察已提交的图。接纳失败、等待撤回与图自身失败分别报告。 */
[[nodiscard]] inline task<async_outcome<jobs::job_status>> try_await_job(jobs::job_run run) {
  auto& runtime = co_await this_coro::runtime{};
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto pair = make_unique_completion<jobs::job_status>(runtime);
    if (!pair)
      co_return unexpected{operation_failure{operation_errc::admission_rejected, {}, pair.error()}};
    run.on_complete(unique_function<void(jobs::job_status) noexcept>{
        [source = std::move(pair->first)](jobs::job_status status) noexcept {
          source.try_set_value(status);
        }});
    co_return co_await std::move(pair->second).observe();
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    co_return unexpected{
        operation_failure{operation_errc::admission_rejected, {}, submit_error::out_of_memory}};
  }
#endif
}

/** @brief 图终态和实际清理通知。丢弃两者都不会撤回作用域责任。 */
struct scoped_job {
  jobs::job_run run;
  shared_operation<jobs::job_status> retired;
};
/** @brief 保留接纳失败来源，作用域接纳先于作业提交。 */
using scoped_job_error = std::variant<submit_error, jobs::job_error>;

namespace detail {
template <class Submit>
result<scoped_job, scoped_job_error> submit_owned(scope& owner, Submit submit) {
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto pair = make_completion<jobs::job_status>(owner);
    if (!pair)
      return unexpected{scoped_job_error{pair.error()}};
    jobs::job_lifetime lifetime{
        owner.get_stop_token(),
        unique_function<void(jobs::job_status) noexcept>{
            [source = std::move(pair->first)](jobs::job_status status) noexcept {
              source.try_set_value(status);
            }}};
    auto run = submit(std::move(lifetime));
    if (!run)
      return unexpected{scoped_job_error{run.error()}};
    return scoped_job{std::move(*run), std::move(pair->second)};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{scoped_job_error{submit_error::out_of_memory}};
  }
#endif
}
} // namespace detail

/** @brief 先登记作用域再提交图。取消请求传至图，工作区与已登记回调释放后归还活动。 */
[[nodiscard]] inline result<scoped_job, scoped_job_error>
submit_job(scope& owner, jobs::scheduler& scheduler, const jobs::job_graph& graph,
           jobs::job_run_options options = {}) {
  return detail::submit_owned(owner, [&](jobs::job_lifetime lifetime) {
    return scheduler.submit_tracked(graph, std::move(lifetime), options);
  });
}

/** @brief 带类型参数的作用域提交，任一阶段接纳失败时均保留参数。 */
template <class T>
[[nodiscard]] result<scoped_job, scoped_job_error>
submit_job(scope& owner, jobs::scheduler& scheduler, const jobs::job_graph_for<T>& graph,
           jobs::run_binding<T>&& binding, jobs::job_run_options options = {}) {
  return detail::submit_owned(owner, [&](jobs::job_lifetime lifetime) {
    return scheduler.submit_tracked(graph, std::move(binding), std::move(lifetime), options);
  });
}
} // namespace caors::integration
