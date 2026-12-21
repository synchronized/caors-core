// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_lane.h"
#include "caors/execution/work_observer.h"
#include "caors/memory/default_resource.h"

#include <cstddef>
#include <string_view>

namespace caors {

/** @brief 固定线程池配置。普通队列席位在启动 worker 前分配。 */
struct thread_pool_options {
  std::size_t worker_count = 1;               ///< 后台线程数，必须大于零。
  std::size_t queue_capacity = 1;             ///< 等待投递或运行的普通任务席位数。
  continuation_slots continuation_capacity{}; ///< 续体默认按需增长，整数指定固定容量。
  std::string_view thread_name{};             ///< 调试器中的 worker 名称，构造时复制 UTF-8 前缀。
  caors::memory_resource& resource = caors::default_resource(); ///< 须活过线程池。
};

/** @brief 多生产者、多 worker 的有界执行器。执行器及适配代码须活过其借用句柄。 */
class CAORS_API thread_pool final {
public:
  /** @brief 查询平台是否支持后台线程。单线程 Web 目标可使用 manual_executor。 */
  [[nodiscard]] static constexpr bool supported() noexcept {
    return config::has_background_threads;
  }
  /** @brief 构造失败时回收已启动的线程。零线程数抛出 invalid_argument，单线程 Web 抛出
   * operation_not_supported 对应的 system_error；禁用异常时以上错误终止进程。 */
  explicit thread_pool(const thread_pool_options& options);
  thread_pool(const thread_pool&) = delete;
  thread_pool& operator=(const thread_pool&) = delete;
  /** @brief 关闭并等待排空，须由池外线程销毁。外部生产者应先兑现或归还许可。 */
  ~thread_pool();
  /** @brief 静止期借用观察器，传 nullptr 注销。观察器及其代码须活过所有在途工作。 */
  void set_work_observer(work_observer* observer) noexcept;
  /** @brief 成功时排队，失败时保留调用方的任务。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept;
  /** @brief 预留一个关闭后仍可使用的续体席位。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() noexcept;
  /** @brief 预留一个可重复唤醒的席位，空闲期间也计入排空。失败保留回调。 */
  [[nodiscard]] result<driver_slot, submit_error>
  reserve_driver(driver_callback&& callback) noexcept;
  /** @brief 在当前执行器中创建独立容量的逻辑队列，返回宿主持有的稳定地址。 */
  [[nodiscard]] result<executor_lane*, submit_error> create_lane(executor_lane_options options);
  /** @brief 停止接纳新工作并唤醒 worker，可由任何线程重复调用。已有许可和持续席位仍有效。 */
  void close() noexcept;
  /** @brief 查询工作是否排空；线程退出由 join 确认。 */
  [[nodiscard]] executor_state state() const noexcept;
  /** @brief 从池外关闭并等待所有 worker 退出。可并发重复调用，本池 worker 调用返回 false。
   * 等待期间仍需有人兑现或归还许可、停止持续席位，否则无法排空。 */
  [[nodiscard]] bool join() noexcept;

private:
  struct impl;
  impl* impl_;
};

} // namespace caors
