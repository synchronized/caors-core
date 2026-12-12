// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/config.h"
#include "caors/jobs/scheduler.h"
#include <algorithm>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>

namespace caors::jobs {
namespace detail {
inline result<job_run, job_error> submit_parallel(scheduler& s, job_graph_builder&& builder) {
  auto graph = std::move(builder).build();
  if (!graph)
    return unexpected{graph.error()};
  return s.submit(*graph);
}
}
/** @brief 一个节点负责的半开索引区间 [first,last)。 */
struct index_range {
  std::size_t first, last;
};
/** @brief 已追加算法在父图中的两个依赖端点。 */
struct job_fragment {
  job_id entry, exit;
};
/** @brief 根据建议并发度选择粒度，空输入也返回正数。参数为零返回 invalid。 */
inline result<std::size_t, job_error> partition_grain(std::size_t count,
                                                      std::size_t concurrency_hint,
                                                      std::size_t minimum_grain = 1) noexcept {
  if (!concurrency_hint || !minimum_grain)
    return unexpected{job_error::invalid};
  return (std::max)(minimum_grain, count / concurrency_hint + (count % concurrency_hint != 0));
}
namespace detail {
template <class F>
void build_blocks(job_graph_builder& graph, std::size_t count, std::size_t grain, F fn) {
  auto body = std::make_shared<const F>(std::move(fn));
  for (std::size_t first = 0; first < count;) {
    const auto last = first + (std::min)(grain, count - first);
    graph.add([range = index_range{first, last}, body](job_context& ctx) noexcept {
      std::invoke(*body, ctx, range);
    });
    first = last;
  }
}
}
/** @brief 将分块算法原子追加到构建器。空输入的两个端点使用同一空节点。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, job_context&, index_range>
result<job_fragment, job_error> add_parallel_for_blocks(job_graph_builder& graph, std::size_t count,
                                                        std::size_t grain, F fn) {
  if (!grain)
    return unexpected{job_error::invalid};
  job_graph_builder part;
  const auto entry = part.add([](job_context&) noexcept {});
  auto exit = entry;
  if (count) {
    detail::build_blocks(part, count, grain, std::move(fn));
    exit = part.add([](job_context&) noexcept {});
    for (job_id i = entry + 1; i < exit; ++i) {
      (void)part.precede(entry, i);
      (void)part.precede(i, exit);
    }
  }
  auto offset = graph.append(std::move(part));
  if (!offset)
    return unexpected{offset.error()};
  return job_fragment{*offset + entry, *offset + exit};
}
/** @brief 组合逐元素算法并返回片段端点。每次进入元素前检查取消。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, std::size_t>
result<job_fragment, job_error> add_parallel_for(job_graph_builder& graph, std::size_t count,
                                                 std::size_t grain, F fn) {
  return add_parallel_for_blocks(
      graph, count, grain, [fn = std::move(fn)](job_context& ctx, index_range range) noexcept {
        for (auto i = range.first; i < range.last && !ctx.stop_requested(); ++i)
          std::invoke(fn, i);
      });
}
/** @brief 构建可供同步或调度执行的分块图。块内协作取消由回调处理。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, job_context&, index_range>
result<job_graph, job_error> make_parallel_for_blocks_graph(std::size_t count, std::size_t grain,
                                                            F fn) {
  if (!grain)
    return unexpected{job_error::invalid};
  job_graph_builder builder;
  detail::build_blocks(builder, count, grain, std::move(fn));
  return std::move(builder).build();
}
/** @brief 在节点回调内接纳结构化分块子图，构图分配失败转换为 out_of_memory。 */
template <class F>
  requires std::is_nothrow_invocable_v<const std::decay_t<F>&, job_context&, index_range> &&
           std::is_nothrow_constructible_v<std::decay_t<F>, F&&> &&
           std::is_nothrow_move_constructible_v<std::decay_t<F>>
result<void, job_error> parallel_for_joined(job_context& parent, std::size_t count,
                                            std::size_t grain, F&& fn) noexcept {
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto graph = make_parallel_for_blocks_graph(count, grain, std::forward<F>(fn));
    if (!graph)
      return unexpected{graph.error()};
    return parent.spawn_joined(*graph);
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{job_error::out_of_memory};
  } catch (const std::length_error&) {
    return unexpected{job_error::full};
  }
#endif
}
/** @brief 提交分块图，各块可同时调用同一回调并独立使用节点 Scratch。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, job_context&, index_range>
result<job_run, job_error> parallel_for_blocks(scheduler& s, std::size_t count, std::size_t grain,
                                               F fn) {
  auto graph = make_parallel_for_blocks_graph(count, grain, std::move(fn));
  if (!graph)
    return unexpected{graph.error()};
  return s.submit(*graph);
}
/** @brief 按固定 grain 分块处理 [0,count)，各块可并发调用同一无异常函数。 */
template <class F>
  requires std::is_nothrow_invocable_v<const F&, std::size_t>
result<job_run, job_error> parallel_for(scheduler& s, std::size_t count, std::size_t grain, F fn) {
  return parallel_for_blocks(
      s, count, grain, [fn = std::move(fn)](job_context& ctx, index_range range) noexcept {
        for (auto i = range.first; i < range.last && !ctx.stop_requested(); ++i)
          std::invoke(fn, i);
      });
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
namespace detail {
template <class T, std::size_t N, class U, std::size_t M>
bool compatible_ranges(std::span<T, N> input, std::span<U, M> output) noexcept {
  if (input.size() != output.size())
    return false;
  if (input.empty())
    return true;
  if constexpr (std::same_as<std::remove_cv_t<T>, std::remove_cv_t<U>>)
    if (input.data() == output.data())
      return true;
  const std::less<const void*> less;
  return !less(input.data(), output.data() + output.size()) ||
         !less(output.data(), input.data() + input.size());
}
}
/** @brief 分块变换，允许等长的不相交区间或同类型的原位输出。取消可能留下部分结果。 */
template <class T, std::size_t N, class U, std::size_t M, class F>
  requires std::is_nothrow_invocable_v<const F&, const T&> &&
           std::is_nothrow_assignable_v<U&, std::invoke_result_t<const F&, const T&>>
result<job_run, job_error> parallel_transform(scheduler& s, std::span<T, N> input,
                                              std::span<U, M> output, std::size_t grain, F fn) {
  if (!detail::compatible_ranges(input, output))
    return unexpected{job_error::invalid};
  return parallel_for(s, input.size(), grain,
                      [input, output, fn = std::move(fn)](std::size_t i) noexcept {
                        output[i] = std::invoke(fn, std::as_const(input[i]));
                      });
}
/** @brief 选择输出包含或排除当前位置的元素，两种模式都从 initial 开始。 */
enum class scan_mode { inclusive, exclusive };
/** @brief 按固定块序做前缀扫描。combine 须可分组；输入输出保活到终态，取消可留下部分输出。 */
template <class I, std::size_t N, class T, std::size_t M, class F>
  requires std::same_as<std::remove_const_t<I>, T> && std::is_nothrow_copy_constructible_v<T> &&
           std::is_nothrow_copy_assignable_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_invocable_r_v<T, const F&, const T&, const T&>
result<job_run, job_error> parallel_scan(scheduler& s, std::span<I, N> input,
                                         std::span<T, M> output, std::size_t grain, T initial,
                                         scan_mode mode, F combine) {
  if (!grain || !detail::compatible_ranges(input, output) ||
      (mode != scan_mode::inclusive && mode != scan_mode::exclusive))
    return unexpected{job_error::invalid};
  job_graph_builder graph;
  if (input.empty())
    return detail::submit_parallel(s, std::move(graph));
  const auto blocks = 1 + (input.size() - 1) / grain;
  auto offsets = std::make_shared<std::vector<std::optional<T>>>(blocks);
  auto fn = std::make_shared<const F>(std::move(combine));
  for (std::size_t b = 0; b < blocks; ++b) {
    const auto first = b * grain;
    const auto last = first + (std::min)(grain, input.size() - first);
    graph.add([=](job_context& ctx) noexcept {
      T sum = input[first];
      output[first] = sum;
      for (auto i = first + 1; i < last; ++i) {
        if (ctx.stop_requested())
          return;
        sum = static_cast<T>(std::invoke(*fn, std::as_const(sum), std::as_const(input[i])));
        output[i] = sum;
      }
      (*offsets)[b].emplace(sum);
    });
  }
  auto merge = graph.add([offsets, fn, initial](job_context& ctx) noexcept {
    T prefix = initial;
    for (auto& block : *offsets) {
      if (ctx.stop_requested())
        return;
      T next = static_cast<T>(std::invoke(*fn, std::as_const(prefix), std::as_const(*block)));
      *block = prefix;
      prefix = std::move(next);
    }
  });
  for (std::size_t b = 0; b < blocks; ++b) {
    (void)graph.precede(b, merge);
    const auto first = b * grain;
    const auto last = first + (std::min)(grain, input.size() - first);
    auto adjust = graph.add([=](job_context& ctx) noexcept {
      const T& prefix = *(*offsets)[b];
      // 逆序修正可保留 exclusive 扫描所需的前一个局部前缀。
      for (auto i = last; i > first;) {
        if (ctx.stop_requested())
          return;
        --i;
        if (mode == scan_mode::exclusive && i == first)
          output[i] = prefix;
        else
          output[i] = static_cast<T>(
              std::invoke(*fn, prefix, std::as_const(output[i - (mode == scan_mode::exclusive)])));
      }
    });
    (void)graph.precede(merge, adjust);
  }
  return detail::submit_parallel(s, std::move(graph));
}

namespace detail {
template <class I, std::size_t N, class T, class Map, class F>
job_id build_reduction(job_graph_builder& graph, std::span<I, N> items, std::size_t grain,
                       T initial, T& output, Map transform, F combine, bool connect_entry) {
  const auto blocks = items.empty() ? 0 : 1 + (items.size() - 1) / grain;
  auto partial = std::make_shared<std::vector<std::optional<T>>>(blocks);
  auto map = std::make_shared<const Map>(std::move(transform));
  auto fn = std::make_shared<const F>(std::move(combine));
  if (connect_entry)
    graph.add([](job_context&) noexcept {});
  for (std::size_t i = 0; i < blocks; ++i) {
    auto block = items.subspan(i * grain, (std::min)(grain, items.size() - i * grain));
    graph.add([partial, fn, map, block, i](job_context& ctx) noexcept {
      T sum = static_cast<T>(std::invoke(*map, std::as_const(block.front())));
      for (const auto& v : block.subspan(1)) {
        if (ctx.stop_requested())
          return;
        const T value = static_cast<T>(std::invoke(*map, v));
        sum = static_cast<T>(std::invoke(*fn, std::as_const(sum), value));
      }
      (*partial)[i].emplace(sum);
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
  const job_id begin = connect_entry ? 1 : 0;
  for (job_id id = begin; id < last; ++id) {
    if (connect_entry)
      (void)graph.precede(0, id);
    (void)graph.precede(id, last);
  }
  if (connect_entry && !blocks)
    (void)graph.precede(0, last);
  return last;
}
}
/** @brief 先在固定块内从左至右归约，再按块序与 initial 合并。输入及 output 须活到终态。 */
template <class I, std::size_t N, class T, class Map, class F>
  requires(std::is_nothrow_invocable_r_v<T, const Map&, const I&> &&
           std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_invocable_r_v<T, const F&, const T&, const T&>)
result<job_run, job_error> parallel_transform_reduce(scheduler& s, std::span<I, N> items,
                                                     std::size_t grain, T initial, T& output,
                                                     Map transform, F combine) {
  if (!grain)
    return unexpected{job_error::invalid};
  job_graph_builder graph;
  detail::build_reduction(graph, items, grain, initial, output, std::move(transform),
                          std::move(combine), false);
  return detail::submit_parallel(s, std::move(graph));
}
/** @brief 原子追加静态归约片段。每次运行按固定块序写入调用方持有的输出。 */
template <class T, std::size_t N, class F>
  requires(std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_invocable_r_v<T, const F&, const T&, const T&>)
result<job_fragment, job_error> add_parallel_reduce(job_graph_builder& graph,
                                                    std::span<const T, N> input, std::size_t grain,
                                                    T initial, T& output, F combine) {
  if (!grain)
    return unexpected{job_error::invalid};
  job_graph_builder part;
  auto last = detail::build_reduction(
      part, input, grain, initial, output, [](const T& v) noexcept -> const T& { return v; },
      std::move(combine), true);
  auto base = graph.append(std::move(part));
  if (!base)
    return unexpected{base.error()};
  return job_fragment{*base, *base + last};
}
/** @brief 按块内从左到右和块编号顺序归约，取消可能与最终写出竞争。 */
template <class T, std::size_t N, class F>
  requires(std::is_nothrow_copy_constructible_v<T> && std::is_nothrow_move_assignable_v<T> &&
           std::is_nothrow_invocable_r_v<T, const F&, const T&, const T&>)
result<job_run, job_error> parallel_reduce(scheduler& s, std::span<const T, N> items,
                                           std::size_t grain, T initial, T& output, F combine) {
  return parallel_transform_reduce(
      s, items, grain, initial, output, [](const T& value) noexcept -> const T& { return value; },
      std::move(combine));
}
} // namespace caors::jobs
