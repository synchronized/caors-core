// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/containers/list.h"
#include "caors/core/delegate.h"
#include "caors/core/unique_function.h"
#include "caors/events/connection.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::events {

template <typename Signature> class signal;

/**
 * @brief 同步广播信号。
 *
 * 在单一执行域按订阅顺序调用。默认拥有目标，显式 delegate 借用目标。
 * 新增订阅从下一轮（包括嵌套 emit）起可见。广播和清理期间信号须存活。
 */
template <typename... Args> class signal<void(Args...)> final {
public:
  using signature_type = void(Args...);
  using delegate_type = caors::delegate<signature_type>;
  using connection_type = connection;
  using id_type = connection::id_type;

  explicit signal(caors::memory::memory_resource* resource = nullptr)
      : slots_(typename slot_list::allocator_type{resource}), retired_(slots_.get_allocator()),
        owner_(std::make_shared<connection::state>(
            connection::state{this, &disconnect_from_connection})) {}

  ~signal() {
    if (emitting_ || cleaning_) {
      CAORS_FATAL("destroying active signal");
    }
    owner_.reset();
  }

  signal(const signal&) = delete;
  signal& operator=(const signal&) = delete;
  signal(signal&&) = delete;
  signal& operator=(signal&&) = delete;

  /** @brief 返回当前仍处于连接状态的监听者数量。 */
  [[nodiscard]] std::size_t size() const noexcept {
    std::size_t count = 0;
    for (const slot& current : slots_) {
      if (current.connected) {
        ++count;
      }
    }
    return count;
  }

  [[nodiscard]] bool empty() const noexcept { return size() == 0; }

  /** @brief 连接编译期已知的自由函数、静态函数或无捕获 callable。 */
  template <auto Candidate> [[nodiscard]] connection connect() {
    delegate_type callback;
    callback.template connect<Candidate>();
    return connect(callback);
  }

  /** @brief 连接成员函数。对象由调用方持有，signal 不负责生命周期。 */
  template <auto Member, typename Type> [[nodiscard]] connection connect(Type* instance) {
    delegate_type callback;
    callback.template connect<Member>(instance);
    return connect(callback);
  }

  /** @brief 连接 const 成员函数。对象由调用方持有，signal 不负责生命周期。 */
  template <auto Member, typename Type> [[nodiscard]] connection connect(const Type* instance) {
    delegate_type callback;
    callback.template connect<Member>(instance);
    return connect(callback);
  }

  /** @brief 移入已有目标并保留其后备资源。空目标返回空连接。 */
  [[nodiscard]] connection connect(caors::unique_function<signature_type> callback) {
    return add(std::move(callback));
  }

  /** @brief 复制非拥有的委托。调用方须保证借用对象存活。 */
  [[nodiscard]] connection connect(delegate_type callback) {
    if (!callback)
      return {};
    return add(caors::unique_function<signature_type>{*slots_.get_allocator().resource(), callback});
  }

  /** @brief 拥有目标的副本或移动值。传入显式 delegate 可借用现有对象。 */
  template <typename Callable>
    requires std::constructible_from<caors::unique_function<signature_type>,
                                     caors::memory::memory_resource&, Callable>
  [[nodiscard]] connection connect(Callable&& callable) {
    return add(caors::unique_function<signature_type>{*slots_.get_allocator().resource(),
                                                     std::forward<Callable>(callable)});
  }

  /** @brief 断开指定连接。 */
  bool disconnect(connection& current) noexcept { return current.disconnect(); }

  /** @brief 断开指定 id 的连接。 */
  bool disconnect(id_type id) noexcept { return disconnect_id(id); }

  /** @brief 断开所有已连接订阅，活动广播跳过尚未执行的回调。 */
  void disconnect_all() noexcept {
    for (auto& current : slots_) {
      current.connected = false;
    }
    dirty_ = true;
    compact();
  }

  /** @brief 等价于 disconnect_all()。 */
  void clear() noexcept { disconnect_all(); }

  /** @brief 按连接顺序同步广播。监听者异常会向上传播，已断开的槽在最外层广播退出时清理。 */
  void emit(Args... args) {
    ++emitting_;
    struct emit_scope {
      signal& owner;
      ~emit_scope() {
        if (--owner.emitting_ == 0 && owner.dirty_) {
          owner.compact();
        }
      }
    } scope{*this};
    const auto last_id = next_id_ - 1;
    for (auto& current : slots_) {
      if (current.id > last_id)
        break;
      if (current.connected)
        current.callback(args...);
    }
  }

  /** @brief `emit()` 的调用运算符别名。 */
  void operator()(Args... args) { emit(args...); }

private:
  struct slot {
    explicit slot(caors::unique_function<signature_type>&& fn) : callback(std::move(fn)) {}
    id_type id = 0;
    caors::unique_function<signature_type> callback;
    bool connected = true;
  };

  using slot_list = containers::list<slot>;

  [[nodiscard]] connection add(caors::unique_function<signature_type>&& callback) {
    if (!callback)
      return {};
    // 在独立节点上移动目标，用户移动构造函数可以重入订阅。
    slot_list incoming(slots_.get_allocator());
    auto& current = incoming.emplace_back(std::move(callback));
    if (next_id_ == 0)
      CAORS_FATAL("signal connection id exhausted");
    current.id = next_id_++;
    slots_.splice(slots_.end(), incoming);
    return connection{owner_, current.id};
  }

  static bool disconnect_from_connection(void* owner, id_type id) noexcept {
    auto* target = static_cast<signal*>(owner);
    return target != nullptr && target->disconnect_id(id);
  }

  bool disconnect_id(id_type id) noexcept {
    for (slot& current : slots_) {
      if (current.id != id || !current.connected) {
        continue;
      }

      current.connected = false;
      dirty_ = true;
      compact();
      return true;
    }

    return false;
  }

  void compact() noexcept {
    if (emitting_ || cleaning_)
      return;
    cleaning_ = true;
    while (dirty_) {
      dirty_ = false;
      for (auto it = slots_.begin(); it != slots_.end();) {
        auto current = it++;
        if (!current->connected)
          retired_.splice(retired_.end(), slots_, current);
      }
      // 先摘完节点，再允许捕获对象的析构函数重入信号。
      retired_.clear();
    }
    cleaning_ = false;
  }

  slot_list slots_;
  slot_list retired_;
  std::shared_ptr<connection::state> owner_;
  bool cleaning_ = false;
  id_type next_id_ = 1;
  std::uint32_t emitting_ = 0;
  bool dirty_ = false;
};

template <typename Result, typename... Args> class signal<Result(Args...)> {
  static_assert(std::is_void_v<Result>, "events::signal only supports void return signatures");
};

} // namespace caors::events
