// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/completion.h"
#include "caors/background/module_service.h"

#include <variant>

namespace caors::background {
/** @brief 按来源保留 Async 登记、观察、服务接纳或计算错误。 */
using failure = std::variant<caors::submit_error, operation_failure, submit_error, compute_error>;

/** @brief 单次等待。请求拥有输入并借用服务，实际接纳在宿主线程的任务作用域内发生。 */
class request {
public:
  request(service& owner, operation_id key, byte_buffer input, limits cap) noexcept
      : owner_(owner), key_(key), input_(std::move(input)), cap_(cap) {}

  /** @brief 撤回观察或 no_permit 只结束等待，输入资源与服务须保活至实际结算。 */
  friend task<result<output, failure>> caors_as_task(scope& parent, request req) {
    auto pair = make_unique_completion<result<output, compute_error>>(parent);
    if (!pair)
      co_return unexpected{failure{pair.error()}};
    auto accepted = req.start(std::move(pair->first));
    if (!accepted)
      co_return unexpected{failure{accepted.error()}};
    auto observed = co_await std::move(pair->second).observe();
    if (!observed)
      co_return unexpected{failure{observed.error()}};
    if (!*observed)
      co_return unexpected{failure{observed->error()}};
    co_return std::move(**observed);
  }

private:
  result<ticket, submit_error> start(completion_source<result<output, compute_error>> source) {
    return owner_.accept(
        key_, input_, cap_,
        service::sink{[s = std::move(source)](result<output, compute_error>&& item) noexcept {
          s.try_set_value(std::move(item));
        }});
  }
  service& owner_;
  operation_id key_;
  byte_buffer input_;
  limits cap_;
};

/** @brief 立即接管输入。宿主独立推进服务与恢复执行器，拒绝时也不退回输入。 */
[[nodiscard]] inline request submit(service& owner, operation_id key, byte_buffer input,
                                    limits cap) noexcept {
  return {owner, key, std::move(input), cap};
}

template <const auto& Module>
template <const auto& S>
  requires detail::module_operation<Module, S>
request module_service<Module>::submit(byte_buffer input, limits cap) noexcept {
  return background::submit(service_, list::template key<S>(), std::move(input), cap);
}
} // namespace caors::background
