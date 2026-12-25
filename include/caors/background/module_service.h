// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/background/operation_list.h"
#include "caors/background/service.h"

namespace caors::background {
class request;

namespace detail {
template <const auto& Module, const auto& S>
concept module_operation = std::remove_cvref_t<decltype(Module)>::list::template contains<S>;
}

/** @brief 绑定静态模块的单宿主线程服务。生命周期、预算和排空要求同 service。 */
template <const auto& Module> class module_service final {
  using list = typename std::remove_cvref_t<decltype(Module)>::list;
  service service_;

public:
  /** @brief 根据模块创建独立服务。借用的执行器须保活到排空。 */
  module_service(const backend& config, std::size_t budget) : service_(config, Module, budget) {}
  /** @brief 仅接纳模块内操作，成功后移入输入。 */
  template <const auto& S>
    requires detail::module_operation<Module, S>
  [[nodiscard]] auto try_submit(byte_buffer& input, limits cap) noexcept {
    return service_.try_submit(list::template key<S>(), input, cap);
  }
  /** @brief 立即接管输入，需包含 integration/background_async.h。 */
  template <const auto& S>
    requires detail::module_operation<Module, S>
  [[nodiscard]] request submit(byte_buffer input, limits cap) noexcept;
  /** @brief 查询接纳状态。 */
  [[nodiscard]] auto status() const noexcept { return service_.status(); }
  /** @brief 尝试取消本服务的请求。 */
  [[nodiscard]] bool cancel(ticket id) noexcept { return service_.cancel(id); }
  /** @brief 推进队列并发布终态。 */
  auto poll() noexcept { return service_.poll(); }
  /** @brief 取走最早的轮询完成记录。 */
  [[nodiscard]] auto try_receive() noexcept { return service_.try_receive(); }
  /** @brief 停止接纳并开始排空。 */
  void close() noexcept { service_.close(); }
  /** @brief 是否已排空。 */
  [[nodiscard]] bool drained() const noexcept { return service_.drained(); }
  /** @brief 查询当前占用预算。 */
  [[nodiscard]] auto held() const noexcept { return service_.held(); }
};
} // namespace caors::background
