// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/error.h"
#include "caors/base/export.h"

#include <atomic>
#include <charconv>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <source_location>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

namespace caors {

/** @brief 按严重程度递增的日志级别。 */
enum class log_level { trace = -1, debug = 0, info, warning, error, fatal };

/** @brief 由宿主跨任务显式传递，零表示未提供关联标识。 */
struct log_context {
  std::uint64_t trace{}, span{};
};

/** @brief 源位置在同步回调期间借用，进入缓冲时随记录复制。 */
struct log_site {
  std::string_view file{}, function{};
  std::uint_least32_t line{};
};

/** @brief 同步发射时借用的结构化字段，错误分类须存活至发射结束。 */
struct log_message {
  log_level level;
  std::string_view category{};
  std::string_view source{};
  log_context context{};
  caors::error result{};
  log_site site{};
  std::string_view text{};
};

/** @brief 同步借用的日志。类别与正文只保证在本次回调期间有效。 */
struct log_record {
  log_level level;
  std::chrono::steady_clock::time_point timestamp;
  std::thread::id thread;
  std::string_view category{};
  std::string_view text;
  std::string_view channel{}, source{};
  log_context context{};
  std::uint64_t sequence{};
  int result_value{};
  std::string_view result_category{};
  bool truncated{};
  log_site site{};
};

/** @brief 日志接收端。多个生产线程可同时调用，异步接收需自行复制记录。 */
class log_sink {
public:
  virtual ~log_sink() = default;
  /** @brief 同步处理记录。外部实现抛出的异常由 logger 或 log_buffer::drain 隔离。 */
  virtual void write(const log_record& record) = 0;
};

/** @brief 编译期检查 {} 个数与转义花括号，保留调用处位置。 */
template <std::size_t Count> struct log_pattern {
  const std::string_view text;
  const std::source_location location;

  template <std::size_t N>
  consteval log_pattern(const char (&literal)[N],
                        std::source_location site = std::source_location::current())
      : text(literal, N - 1), location(site) {
    if (literal[N - 1] != '\0')
      std::abort();
    std::size_t args = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
      const char ch = text[i];
      if (ch != '{' && ch != '}')
        continue;
      if (++i == text.size())
        std::abort();
      if (ch == '{' && text[i] == '}')
        ++args;
      else if (ch != text[i])
        std::abort();
    }
    if (args != Count)
      std::abort();
  }
};

namespace detail {
inline log_site log_call_site(std::source_location where) noexcept {
  std::string_view file = where.file_name();
  return {file.substr(file.find_last_of("/\\") + 1), where.function_name(), where.line()};
}

template <class T> void append_log_arg(std::string& text, const T& arg) {
  if constexpr (std::is_null_pointer_v<T>)
    text += "(null)";
  else if constexpr (std::is_same_v<T, char>)
    text.push_back(arg);
  else if constexpr (std::is_same_v<T, bool>)
    text += arg ? "true" : "false";
  else if constexpr (std::is_arithmetic_v<T>) {
    char buffer[128];
    auto end = std::to_chars(buffer, buffer + sizeof(buffer), arg);
    if (end.ec == std::errc{})
      text.append(buffer, end.ptr);
  } else {
    if constexpr (std::is_pointer_v<T>) {
      if (!arg) {
        text += "(null)";
        return;
      }
    }
    text += std::string_view{arg};
  }
}

// 模式已在编译期验证。按顺序消费占位符，避免为每个参数构造临时字符串。
template <class... Args> std::string render_log(std::string_view pattern, const Args&... args) {
  std::string text;
  auto literal = [&] {
    while (!pattern.empty()) {
      const char c = pattern.front();
      pattern.remove_prefix(1);
      if (c == '{' || c == '}') {
        const auto next = pattern.front();
        pattern.remove_prefix(1);
        if (c != next)
          break;
      }
      text.push_back(c);
    }
  };
  ((literal(), append_log_arg(text, args)), ...);
  literal();
  return text;
}

template <class Derived> class log_api {
  const Derived& self() const noexcept { return static_cast<const Derived&>(*this); }

public:
  /** @brief 发射完整消息，文本只需在本次调用期间有效。 */
  void write(log_message message) const noexcept { write_text(message, message.text); }
  /** @brief 立即借用现有文本，原样写入，包括花括号。 */
  void write_text(log_message message, std::string_view text) const noexcept {
    self().write(message, [&] { return text; });
  }
  /** @brief 通过级别筛选后调用自定义格式化器。 */
  template <class F, class... Args>
    requires std::invocable<F, Args...>
  void format(log_message message, F&& fn, Args&&... args) const noexcept {
    self().write(message, [&]() -> decltype(auto) {
      return std::invoke(std::forward<F>(fn), std::forward<Args>(args)...);
    });
  }
  /** @brief 通过筛选后展开 {}，实参仍由调用方求值。 */
  template <class... Args>
  void format(log_message message, log_pattern<sizeof...(Args)> pattern,
              Args&&... args) const noexcept {
    if (!message.site.line)
      message.site = log_call_site(pattern.location);
    self().write(message, [&] { return render_log(pattern.text, args...); });
  }
  /** @brief 以指定等级记录带位置的文本。 */
  template <class... Args>
    requires((!std::invocable<Args&>) && ...)
  void write(log_level level, log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    format({level, {}}, pattern, std::forward<Args>(args)...);
  }
  /** @brief 记录 trace 级别的诊断。 */
  template <class... Args>
  void trace(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::trace, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 trace 日志后求值。 */
  template <class F>
  void trace_lazy(F&& fn,
                  std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::trace, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
  /** @brief 记录 debug 级别的诊断。 */
  template <class... Args>
  void debug(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::debug, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 debug 日志后求值。 */
  template <class F>
  void debug_lazy(F&& fn,
                  std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::debug, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
  /** @brief 记录 info 级别的诊断。 */
  template <class... Args>
  void info(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::info, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 info 日志后求值。 */
  template <class F>
  void info_lazy(F&& fn,
                 std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::info, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
  /** @brief 记录 warning 级别的诊断。 */
  template <class... Args>
  void warning(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::warning, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 warning 日志后求值。 */
  template <class F>
  void warning_lazy(F&& fn,
                    std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::warning, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
  /** @brief 记录 error 级别的诊断。 */
  template <class... Args>
  void error(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::error, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 error 日志后求值。 */
  template <class F>
  void error_lazy(F&& fn,
                  std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::error, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
  /** @brief 记录致命级别诊断，不终止程序。 */
  template <class... Args>
  void critical(log_pattern<sizeof...(Args)> pattern, Args&&... args) const noexcept {
    write(log_level::fatal, pattern, std::forward<Args>(args)...);
  }
  /** @brief 仅在接纳 critical 日志后求值。 */
  template <class F>
  void critical_lazy(F&& fn,
                     std::source_location where = std::source_location::current()) const noexcept {
    self().write(log_message{log_level::fatal, {}, {}, {}, {}, log_call_site(where)},
                 std::forward<F>(fn));
  }
};
} // namespace detail

/** @brief 将诊断写到标准错误流。宿主负责终端编码和重定向。 */
class CAORS_API console_sink final : public log_sink {
public:
  /** @brief 每次回调写一行，不保留记录或保证物理落盘。 */
  void write(const log_record& record) override;
};

/** @brief 宿主持有的同步日志入口。允许并发写入，配置和析构须等待所有写入结束。 */
class logger final : public detail::log_api<logger> {
public:
  using detail::log_api<logger>::write;
  /** @brief 默认构造为宿主同步入口，使用 set_sink 配置。 */
  constexpr logger() noexcept = default;
  /** @brief 静态频道入口，未指定独立接收端时跟随默认路由。 */
  template <std::size_t N>
  consteval explicit logger(const char (&channel)[N]) : channel_(channel, N - 1) {
    if (channel[N - 1] != '\0')
      std::abort();
  }
  /** @brief 借用接收端至下一次配置或销毁。传入空指针解除独立接收端，有频道时恢复默认路由。 */
  void set_sink(log_sink* sink, log_level minimum = log_level::debug) noexcept {
    sink_ = sink;
    minimum_ = minimum;
  }
  /** @brief 是否已配置接收端并达到最低级别。 */
  [[nodiscard]] bool enabled(log_level level) const noexcept {
    return sink_ ? level >= minimum_ : channel_.data() != nullptr && default_enabled(level);
  }

  /** @brief 启用后才调用 make_text。返回的字符串或视图须可用于本次同步回调。 */
  template <typename Format>
    requires std::invocable<Format&>
  void write(log_level level, std::string_view category, Format&& make_text) const noexcept {
    write(log_message{level, category}, channel_, make_text);
  }

  /** @brief 结构化写入，接纳后才调用回调。 */
  template <class F> void write(log_message message, F&& fn) const noexcept {
    write(message, channel_, std::forward<F>(fn));
  }
  /** @brief 同步生成结构化记录，错误仅保存类别名和值。序号只在同一入口内分配。 */
  template <typename Format>
  void write(log_message message, std::string_view channel, Format&& make_text) const noexcept {
    auto send = [&](log_sink& sink, std::uint64_t sequence) {
      auto&& text = make_text();
      log_record record{message.level,
                        std::chrono::steady_clock::now(),
                        std::this_thread::get_id(),
                        message.category,
                        text,
                        channel,
                        message.source,
                        message.context,
                        sequence};
      record.site = message.site;
      if (message.result.failed()) {
        auto code = message.result.code();
        record.result_value = code.value();
        record.result_category = code.category().name();
      }
      sink.write(record);
    };
    deliver(channel, message.level, &send,
            [](void* context, log_sink& sink, std::uint64_t sequence) {
              (*static_cast<decltype(send)*>(context))(sink, sequence);
            });
  }
  /** @brief 同步接收端的重入丢弃数。默认路由发射请查询该路由的计数。 */
  [[nodiscard]] std::size_t reentrant() const noexcept {
    return reentrant_.load(std::memory_order_relaxed);
  }
  /** @brief 同步接收端的格式化及回调异常数。默认路由发射请查询该路由的计数。 */
  [[nodiscard]] std::size_t failures() const noexcept {
    return failures_.load(std::memory_order_relaxed);
  }

private:
  CAORS_API bool default_enabled(log_level level) const noexcept;
  CAORS_API void deliver(std::string_view channel, log_level level, void* context,
                         void (*send)(void*, log_sink&, std::uint64_t)) const noexcept;
  std::string_view channel_{};
  mutable std::atomic<std::uint64_t> sequence_{};
  log_sink* sink_ = nullptr;
  log_level minimum_ = log_level::debug;
  mutable std::atomic<std::size_t> reentrant_{0}, failures_{0};
};
} // namespace caors
