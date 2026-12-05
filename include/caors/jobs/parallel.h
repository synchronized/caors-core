// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/jobs/scheduler.h"
#include <algorithm>
#include <functional>
#include <optional>
#include <span>

namespace caors::jobs {
namespace detail {
inline result<job_run, job_error> submit_parallel(scheduler& s, job_graph_builder&& builder) {
  auto graph = std::move(builder).build();
  if (!graph)
    return unexpected{graph.error()};
  return s.submit(*graph);
}
}
/** @brief 按固定 grain 分块处理 [0,count)，各块可并发调用同一无异常函数。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, std::size_t>
result<job_run, job_error> parallel_for(scheduler& s, std::size_t count, std::size_t grain, F fn) {
  if (!grain)
    return unexpected{job_error::invalid};
  auto body = std::make_shared<const F>(std::move(fn));
  job_graph_builder graph;
  for (std::size_t first = 0; first < count;) {
    const auto end = first + (std::min)(grain, count - first);
    graph.add([first, end, body](job_context& ctx) noexcept {
      for (auto i = first; i < end && !ctx.stop_requested(); ++i)
        std::invoke(*body, i);
    });
    first = end;
  }
  return detail::submit_parallel(s, std::move(graph));
}
/** @brief 并行访问借用区间；元素须活到 run 终态，调用者负责并发访问约束。 */
template <class T, std::size_t N, class F>
  requires std::is_nothrow_invocable_v<const F&, T&>
result<job_run, job_error> parallel_for_each(scheduler& s, std::span<T, N> items, std::size_t grain,
                                             F fn) {
  return parallel_for(s, items.size(), grain, [items, fn = std::move(fn)](std::size_t i) noexcept {
    std::invoke(fn, items[i]);
  });
}
/** @brief 先在固定块内从左至右归约，再按块序与 initial 合并。输入及 output 须活到终态。 */
template <class T, std::size_t N, class F>
  requires(std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_invocable_r_v<T, const F&, const T&, const T&>)
result<job_run, job_error> parallel_reduce(scheduler& s, std::span<const T, N> items,
                                           std::size_t grain, T initial, T& output, F combine) {
  if (!grain)
    return unexpected{job_error::invalid};
  const auto blocks = items.empty() ? 0 : 1 + (items.size() - 1) / grain;
  auto partial = std::make_shared<std::vector<std::optional<T>>>(blocks);
  auto fn = std::make_shared<const F>(std::move(combine));
  job_graph_builder graph;
  for (std::size_t i = 0; i < blocks; ++i) {
    auto block = items.subspan(i * grain, (std::min)(grain, items.size() - i * grain));
    graph.add([partial, fn, block, i](job_context& ctx) noexcept {
      auto& sum = (*partial)[i].emplace(block.front());
      for (const auto& v : block.subspan(1)) {
        if (ctx.stop_requested())
          return;
        sum = static_cast<T>(std::invoke(*fn, std::as_const(sum), v));
      }
    });
  }
  auto last = graph.add([partial, fn, initial, &output](job_context& ctx) noexcept {
    auto sum = initial;
    for (const auto& p : *partial) {
      if (ctx.stop_requested())
        return;
      sum = static_cast<T>(std::invoke(*fn, std::as_const(sum), *p));
    }
    output = std::move(sum);
  });
  for (job_id i = 0; i < blocks; ++i)
    (void)graph.precede(i, last);
  return detail::submit_parallel(s, std::move(graph));
}
} // namespace caors::jobs
