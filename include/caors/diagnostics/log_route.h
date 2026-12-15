// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/containers/vector.h"
#include "caors/diagnostics/logger.h"

#include <functional>
#include <memory>
#include <mutex>
#include <utility>

namespace caors {
/** @brief 匹配完整频道或以点分隔的子频道，最长前缀优先，等长时后者优先。 */
struct channel_filter {
  caors::string prefix;
  log_level minimum;
};

/** @brief 宿主共享持有的不可变路由。接收端可并发调用，关闭后拒绝新的发射。 */
class CAORS_API log_route final {
public:
  log_route(std::shared_ptr<log_sink> sink, log_level minimum = log_level::debug,
            caors::vector<channel_filter> filters = {});
  /** @brief 按频道和级别检查当前配置，不预留发射资格。 */
  [[nodiscard]] bool enabled(std::string_view channel, log_level level) const noexcept;
  /** @brief 停止接纳，返回是否已无在途回调。宿主可重复轮询，回调内也可调用。 */
  bool close() noexcept;
  /** @brief 获取此路由的递归丢弃与异常计数。 */
  [[nodiscard]] std::size_t reentrant() const noexcept { return target_.reentrant(); }
  [[nodiscard]] std::size_t failures() const noexcept { return target_.failures(); }
  /** @brief 取得在途资格后同步发射。调用方须在本次调用结束前持有路由。 */
  template <typename Format>
  void write(std::string_view channel, log_message message, Format&& make_text) noexcept {
    if (!acquire(channel, message.level))
      return;
    target_.write(message, channel, make_text);
    release();
  }

private:
  friend class logger;
  bool acquire(std::string_view channel, log_level level) noexcept;
  void release() noexcept;
  bool matches(std::string_view channel, log_level level) const noexcept;
  std::shared_ptr<log_sink> sink_;
  log_level minimum_;
  caors::vector<channel_filter> filters_;
  logger target_;
  mutable std::mutex mutex_;
  std::size_t active_{};
  bool closed_{};
};

/** @brief 替换共享 Runtime 的弱绑定，不关闭旧路由。空值解除绑定。 */
CAORS_API void set_default_log_route(const std::shared_ptr<log_route>& route) noexcept;
/** @brief 单次解析并保活当前默认路由，宿主释放后返回空。 */
[[nodiscard]] CAORS_API std::shared_ptr<log_route> default_log_route() noexcept;

/** @brief 仅保存静态频道文本，构造不访问 Runtime，每次发射解析最新默认路由。 */
class log_emitter final : public detail::log_api<log_emitter> {
public:
  using detail::log_api<log_emitter>::write;
  template <std::size_t N>
  consteval explicit log_emitter(const char (&name)[N]) : channel_(name, N - 1) {
    if (name[N - 1] != '\0')
      std::abort();
  }
  /** @brief 禁用或关闭时不调用格式化器。 */
  template <typename Format> void write(log_message message, Format&& make_text) const noexcept {
    if (auto route = default_log_route())
      route->write(channel_, message, make_text);
  }

  /** @brief 查询当前路由状态，不为后续写入保留资格。 */
  [[nodiscard]] bool enabled(log_level level) const noexcept {
    auto route = default_log_route();
    return route && route->enabled(channel_, level);
  }

private:
  std::string_view channel_;
};

/** @brief 拥有动态频道名，弱绑定指定路由，默认路由变化不会改变绑定。 */
class bound_logger final : public detail::log_api<bound_logger> {
public:
  using detail::log_api<bound_logger>::write;
  bound_logger(std::string_view channel, const std::shared_ptr<log_route>& route)
      : channel_(channel), route_(route) {}
  /** @brief 路由到期时直接返回，不调用格式化器。 */
  template <typename Format> void write(log_message message, Format&& make_text) const noexcept {
    if (auto route = route_.lock())
      route->write(channel_, message, make_text);
  }

  /** @brief 查询当前路由状态，不为后续写入保留资格。 */
  [[nodiscard]] bool enabled(log_level level) const noexcept {
    auto route = route_.lock();
    return route && route->enabled(channel_, level);
  }

private:
  caors::string channel_;
  std::weak_ptr<log_route> route_;
};
} // namespace caors
