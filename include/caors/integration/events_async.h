// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/completion.h"
#include "caors/events/sink.h"

#include <concepts>
#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <utility>

namespace caors::integration {
namespace detail {

// 撤回等待能与载荷复制重叠。复制异常只归获胜的等待者，避免产生无人观察的外部操作错误。
template <class Event> struct event_snapshot {
  explicit event_snapshot(const Event& event) noexcept {
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      value.emplace(event);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      error = std::current_exception();
    }
#endif
  }
  std::optional<Event> value;
  std::exception_ptr error;
};

} // namespace detail

/**
 * @brief 任务开始执行时订阅下一次事件，返回拥有该事件副本的只读结果。
 *
 * 在事件源所属的串行执行域内启动、恢复，并在同一域发布和断开。source 须有效至安装订阅。
 * 订阅后事件源销毁或订阅被清除会取消等待。其他线程可请求任务取消，宿主须继续驱动原执行器。
 * 事件副本须拥有所需数据，异步资源及载荷代码须活过返回的共享结果。
 */
template <std::copy_constructible Event>
[[nodiscard]] caors::task<std::shared_ptr<const Event>>
await_event(caors::sink<void(const Event&)> source) {
  auto& runtime = co_await caors::this_coro::runtime{};
  const std::stop_token token = co_await caors::this_coro::cancellation_token{};
  if (token.stop_requested())
    caors::detail::raise(caors::operation_cancelled{});
  auto pair = caors::make_completion<detail::event_snapshot<Event>>(runtime);
  if (!pair)
    caors::detail::raise(std::runtime_error{"cannot admit event wait"});
  caors::scoped_connection subscription;
  subscription.reset(source.connect(
      [&subscription, token, producer = std::move(pair->first)](const Event& event) noexcept {
        // 复制事件可能重入发布。先断开，确保一次等待只处理第一条通知。
        subscription.disconnect();
        if (token.stop_requested())
          producer.try_set_cancelled();
        else
          producer.try_set_value(event);
      }));
  auto snapshot = co_await pair->second;
  if (snapshot->error)
    std::rethrow_exception(snapshot->error);
  co_return std::shared_ptr<const Event>{snapshot, std::addressof(*snapshot->value)};
}

} // namespace caors::integration
