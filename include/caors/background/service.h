// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/core/byte_buffer.h"
#include "caors/execution/executor_ref.h"
#include "caors/memory/unique_ptr.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace caors::background {
/** @brief 应用内操作编号与字节格式版本，均从一开始。 */
struct operation_id {
  std::uint32_t id, version;
  friend bool operator==(operation_id, operation_id) = default;
};

/** @brief 计算入口只在调用期间借用字节，返回已初始化长度或应用错误码。 */
using compute_fn = result<std::size_t, std::uint32_t> (*)(std::span<const std::byte>,
                                                          std::span<std::byte>) noexcept;

namespace detail {
struct owned_access;
}

/** @brief 生产端独占的连续载荷，可附带按值保存的小型字节头。 */
class owned_bytes {
public:
  /** @brief 接管分配块。size 为有效长度，capacity 为整块容量，均不含头部。
   * 不得借用输入。释放器须匹配分配方式，允许任意线程调用并保活到结果释放。
   */
  template <std::size_t N = 0>
    requires(N <= 32)
  static owned_bytes adopt(caors::unique_ptr<std::byte> data, std::size_t size,
                           std::size_t capacity,
                           const std::array<std::byte, N>& prefix = {}) noexcept {
    owned_bytes bytes;
    bytes.data_ = std::move(data);
    bytes.size_ = size;
    bytes.capacity_ = capacity;
    bytes.prefix_size_ = N;
    for (std::size_t i = 0; i < N; ++i)
      bytes.prefix_[i] = prefix[i];
    return bytes;
  }

private:
  friend class service;
  friend struct detail::owned_access;
  owned_bytes() = default;
  caors::unique_ptr<std::byte> data_;
  std::size_t size_{}, capacity_{}, prefix_size_{};
  std::array<std::byte, 32> prefix_{};
};

namespace detail {
// Native 和生成的 Worker 使用同一组边界检查，校验后才构造借用视图。
struct owned_access {
  static bool valid(const owned_bytes& bytes, std::size_t limit) noexcept {
    return bytes.prefix_size_ <= limit && bytes.capacity_ <= limit - bytes.prefix_size_ &&
           bytes.size_ <= bytes.capacity_ && (bytes.data_ || !bytes.capacity_);
  }
  static std::span<const std::byte> prefix(const owned_bytes& bytes) noexcept {
    return {bytes.prefix_.data(), bytes.prefix_size_};
  }
  static std::span<const std::byte> payload(const owned_bytes& bytes) noexcept {
    return {bytes.data_.get(), bytes.size_};
  }
};
}

/** @brief 仅借用输入，返回的头部与载荷容量之和不得超过第二个参数。 */
using owned_compute_fn = result<owned_bytes, std::uint32_t> (*)(std::span<const std::byte>,
                                                                std::size_t) noexcept;

/** @brief 操作的结果存储方式。 */
enum class output_mode { preallocated, owned };

/** @brief 静态操作声明。Native 入口须保活至排空，Web 宿主使用生成的空入口。 */
struct operation {
  operation_id key;
  std::size_t max_input, max_output;
  compute_fn compute;
  owned_compute_fn compute_owned{};
  output_mode mode = output_mode::preallocated;

  /** @brief 声明由操作自行分配并移交结果的入口。 */
  static constexpr operation owned(operation_id key, std::size_t max_input, std::size_t max_output,
                                   owned_compute_fn fn) noexcept {
    return {key, max_input, max_output, nullptr, fn, output_mode::owned};
  }
};

/** @brief 请求的输出容量和临时工作集预估字节数。 */
struct limits {
  std::size_t output;
  std::size_t scratch{};
};

/** @brief 仅用于原服务的取消和完成匹配。 */
struct ticket {
  std::uint64_t instance, sequence;
  friend bool operator==(ticket, ticket) = default;
};

/** @brief 接纳前拒绝，不产生完成。 */
enum class submit_error {
  closed,
  wrong_thread,
  not_ready,
  unavailable,
  unknown_operation,
  invalid_size,
  full,
  budget_exhausted,
  out_of_memory,
  exhausted
};
/** @brief 接纳后的终态错误类别。 */
enum class compute_errc {
  cancelled,
  dispatch,
  wrong_thread,
  operation_failed,
  invalid_output,
  worker_lost,
  budget_exhausted,
  out_of_memory
};
/** @brief dispatch 保留执行器错误，operation_failed 保留应用码。 */
struct compute_error {
  compute_errc code;
  caors::submit_error dispatch = caors::submit_error::invalid;
  std::uint32_t domain{};
};

/** @brief 独占结果，可活过服务。移动或销毁后旧视图失效。 */
class output {
public:
  output(output&&) noexcept = default;
  output& operator=(output&& other) noexcept {
    if (this != &other) {
      data_ = std::move(other.data_);
      owned_ = std::move(other.owned_);
      size_ = other.size_;
      charge_ = std::move(other.charge_);
    }
    return *this;
  }
  /** @brief 借用已初始化的输出区间。 */
  std::span<const std::byte> view() const noexcept {
    return owned_ ? std::span<const std::byte>{owned_.get(), size_} : data_.view();
  }

private:
  friend class service;
  output() = default;
  memory_budget::reservation charge_;
  byte_buffer data_;
  caors::unique_ptr<std::byte> owned_;
  std::size_t size_{};
};

/** @brief 轮询结果按发布顺序领取，每个票号至多一次。 */
struct completion {
  ticket id;
  result<output, compute_error> value;
};

/** @brief 服务状态。故障后应推进未结算请求并关闭服务。 */
enum class service_status { starting, ready, unavailable, closing, drained };
#if defined(__EMSCRIPTEN__)
/** @brief 专用 Worker 的脚本地址、清单摘要和启动及每次计算的超时毫秒数。 */
struct web_worker {
  const char* url;
  const char* manifest;
  unsigned timeout_ms = 10000;
};
#endif

/** @brief 单宿主线程的 后台服务，所有接口只在创建线程调用，不可重入。
 * 一个在途位和一个等待位，未领取的完成占用轮询名额。执行器须持续执行已投递工作。
 * 销毁前须关闭并推进至排空。服务不会等待或关闭借用的执行器。
 */
class service final {
public:
  /** @brief 复制非空操作表。无效声明、重复编号或身份耗尽时构造失败。 */
  CAORS_API service(executor_ref executor, std::span<const operation> operations,
                    std::size_t budget);
#if defined(__EMSCRIPTEN__)
  /** @brief 创建独立 Worker。操作表使用构建函数生成的宿主声明，握手完成前拒绝提交。 */
  CAORS_API service(web_worker worker, std::span<const operation> operations, std::size_t budget);
#endif
  CAORS_API ~service();
  /** @brief 查询接纳状态。ready 仍受预算和队列限制。 */
  [[nodiscard]] CAORS_API service_status status() const noexcept;
  service(const service&) = delete;
  service& operator=(const service&) = delete;
  /** @brief 成功才移入输入，空闲即投递。输入资源及其预算须保持有效至完成或排空。
   * 提交后禁止通过旧别名访问输入。投递失败仍通过完成记录报告。
   */
  [[nodiscard]] CAORS_API result<ticket, submit_error>
  try_submit(operation_id key, byte_buffer& input, limits cap) noexcept;
  /** @brief 尝试锁定取消，后台实际返回前不回收在途存储。 */
  CAORS_API bool cancel(ticket id) noexcept;
  /** @brief 发布最多两个终态并推进队列，返回本次结算数量。 */
  CAORS_API std::size_t poll() noexcept;
  /** @brief 取走最早发布的完成记录。 */
  [[nodiscard]] CAORS_API std::optional<completion> try_receive() noexcept;
  /** @brief 幂等停止接纳，取消未决工作并丢弃未领取的结果。 */
  CAORS_API void close() noexcept;
  /** @brief 关闭后无在途、等待或待领取记录。外部持有结果不影响排空。 */
  [[nodiscard]] CAORS_API bool drained() const noexcept;
  /** @brief 当前工作集占用，含已领取但尚未销毁的输出上限。 */
  [[nodiscard]] CAORS_API std::size_t held() const noexcept;

private:
  friend class request;
  using sink = unique_function<void(result<output, compute_error>&&) noexcept>;
  CAORS_API result<ticket, submit_error> accept(operation_id, byte_buffer&, limits, sink) noexcept;
  struct impl;
  std::unique_ptr<impl> state_;
};
} // namespace caors::background
