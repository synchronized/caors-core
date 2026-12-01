// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_CONNECTION_H_
#define CAORS_CORE_CONNECTION_H_

#include <cstdint>
#include <memory>
#include <utility>

namespace caors::core {

template <typename Signature> class signal;

/** @brief 单执行域的非拥有订阅句柄。信号销毁后可安全查询和断开，析构不撤销订阅。 */
class connection final {
public:
  using id_type = std::uint64_t;

  connection() noexcept = default;
  connection(const connection&) = delete;
  connection& operator=(const connection&) = delete;

  connection(connection&& other) noexcept { move_from(other); }

  connection& operator=(connection&& other) noexcept {
    if (this != &other) {
      reset();
      move_from(other);
    }
    return *this;
  }

  /** @brief 返回订阅 id；空连接返回 0。 */
  [[nodiscard]] id_type id() const noexcept { return owner_.expired() ? 0 : id_; }

  /** @brief 判断句柄是否仍引用存活的信号，订阅可能已由信号主动清理。 */
  [[nodiscard]] explicit operator bool() const noexcept { return !owner_.expired(); }

  /** @brief 撤销订阅并释放句柄。信号已销毁或订阅已撤销时返回 false。 */
  bool disconnect() noexcept {
    auto owner = owner_.lock();
    const auto id = id_;
    reset();
    return owner && owner->disconnect(owner->signal_address, id);
  }

  /** @brief 释放句柄但不主动断开订阅。 */
  void release() noexcept { reset(); }

private:
  template <typename> friend class signal;
  struct state {
    void* signal_address;
    bool (*disconnect)(void*, id_type) noexcept;
  };

  connection(const std::shared_ptr<state>& owner, id_type id) noexcept : owner_(owner), id_(id) {}
  void reset() noexcept {
    owner_.reset();
    id_ = 0;
  }
  void move_from(connection& other) noexcept {
    owner_ = std::move(other.owner_);
    id_ = std::exchange(other.id_, 0);
  }
  std::weak_ptr<state> owner_;
  id_type id_ = 0;
};

/**
 * @brief RAII 信号连接。
 *
 * `scoped_connection` 析构时自动断开订阅。signal 先销毁时，析构安全地释放失效句柄。
 */
class scoped_connection final {
public:
  scoped_connection() noexcept = default;
  explicit scoped_connection(connection&& current) noexcept : current_(std::move(current)) {}

  scoped_connection(const scoped_connection&) = delete;
  scoped_connection& operator=(const scoped_connection&) = delete;

  scoped_connection(scoped_connection&& other) noexcept : current_(std::move(other.current_)) {}

  scoped_connection& operator=(scoped_connection&& other) noexcept {
    if (this != &other) {
      disconnect();
      current_ = std::move(other.current_);
    }
    return *this;
  }

  ~scoped_connection() noexcept { disconnect(); }

  /** @brief 判断当前是否持有连接句柄。 */
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(current_); }

  /** @brief 手动断开当前连接。 */
  bool disconnect() noexcept { return current_.disconnect(); }

  /** @brief 替换当前连接；旧连接会先断开。 */
  void reset(connection&& next = {}) noexcept {
    disconnect();
    current_ = std::move(next);
  }

  /** @brief 释放连接句柄并交给调用方，析构时不再自动断开。 */
  [[nodiscard]] connection release() noexcept { return std::move(current_); }

private:
  connection current_{};
};

} // namespace caors::core

#endif
