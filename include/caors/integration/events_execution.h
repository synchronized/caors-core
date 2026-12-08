// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/events/sink.h"
#include "caors/execution/executor_ref.h"

#include <concepts>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::integration {

/**
 * @brief 将订阅接收到的事件复制到独立工作项，在目标执行器调用同一个接收函数。
 *
 * source 必须绑定到存活的事件源，target 须活过所有投递。Event
 * 的副本须拥有所需数据。接收函数须可并发用于所选执行器且不抛异常。 投递被拒绝时，在发布线程调用
 * rejected(error, work)，宿主可移动工作项以便重试。
 * 复制、分配及拒绝处理抛出的异常沿同步发布路径传播。
 * 断开只阻止新的投递；已创建的工作项保活接收函数。宿主须保活外部借用和插件代码。
 */
template <class Event, class Receive, class Rejected>
  requires std::copy_constructible<Event> && std::is_nothrow_invocable_v<Receive&, const Event&> &&
           std::invocable<Rejected&, execution::submit_error, execution::work_item&&>
[[nodiscard]] events::connection connect_on(events::sink<void(const Event&)> source,
                                            execution::executor_ref target, Receive receive,
                                            Rejected rejected) {
  return source.connect([target, receive = std::make_shared<Receive>(std::move(receive)),
                         rejected = std::move(rejected)](const Event& event) mutable {
    execution::work_item work{
        [receive, payload = event]() noexcept { std::invoke(*receive, payload); }};
    auto accepted = target.try_post(std::move(work));
    if (!accepted)
      std::invoke(rejected, std::move(accepted).error(), std::move(work));
  });
}

} // namespace caors::integration
