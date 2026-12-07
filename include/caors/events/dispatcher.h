// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/containers/deque.h"
#include "caors/containers/list.h"
#include "caors/containers/small_vector.h"
#include "caors/containers/unordered_map.h"
#include "caors/containers/vector.h"
#include "caors/core/signal.h"
#include "caors/core/sink.h"
#include "caors/memory/resource.h"
#include "caors/memory/resource/default_resource.h"

#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

namespace caors::events {

/** @brief 事件未被接纳的原因，调用方仍持有传入的载荷。 */
enum class enqueue_error { full, closed };

/** @brief 共享事件绑定失败的原因。 */
enum class event_bind_error { wrong_dispatcher, type_already_used };

namespace detail {

using event_key = const void*;

template <typename T> struct event_type_key_storage {
  inline static const int key = 0;
};

template <typename T> [[nodiscard]] event_key event_type_key_of() noexcept {
  using type = std::remove_cv_t<std::remove_reference_t<T>>;
  return &event_type_key_storage<type>::key;
}

} // namespace detail

/**
 * @brief 按事件类型存储并批量派发的同步 dispatcher。
 *
 * `dispatcher`
 * 适合把事件先入队，再在明确的更新时间点批量派发。第一版只保证单线程使用，不做跨线程同步、
 * 优先级、异步调度或监听对象生命周期管理。
 */
class dispatcher final {
  template <typename Event> class typed_event_queue;
  template <typename Event> using event_queue = typed_event_queue<std::remove_cvref_t<Event>>;

public:
  /** @brief 宿主声明的某一事件队列。可复制，只在原派发器存活期间有效。 */
  template <typename Event> class shared_event final {
    friend class dispatcher;
    explicit shared_event(dispatcher& owner, event_queue<Event>& queue) noexcept
        : owner_(&owner), queue_(&queue) {}
    dispatcher* owner_;
    event_queue<Event>* queue_;
  };

  /** @brief 保持本模块的类型绑定。单线程使用，须先于派发器销毁并在插件卸载前释放。 */
  class event_binding final {
    friend class dispatcher;
    event_binding(dispatcher* owner, detail::event_key key) noexcept : owner_(owner), key_(key) {}

  public:
    event_binding(const event_binding&) = delete;
    event_binding& operator=(const event_binding&) = delete;
    event_binding(event_binding&& other) noexcept
        : owner_(std::exchange(other.owner_, nullptr)), key_(other.key_) {}
    event_binding& operator=(event_binding&& other) noexcept {
      if (this != &other) {
        reset();
        owner_ = std::exchange(other.owner_, nullptr);
        key_ = other.key_;
      }
      return *this;
    }
    ~event_binding() { reset(); }

    /** @brief 释放本次绑定。最后一份绑定释放后移除模块地址，宿主保留队列。 */
    void reset() noexcept {
      if (auto* owner = std::exchange(owner_, nullptr))
        owner->release_binding(key_);
    }

  private:
    dispatcher* owner_;
    detail::event_key key_;
  };

  /** @brief capacity 限制所有类型待派发事件的总数，默认为按需增长。资源须活过派发器。 */
  explicit dispatcher(caors::memory::memory_resource* resource = nullptr,
                      std::size_t capacity = std::numeric_limits<std::size_t>::max())
      : resource_(resource != nullptr ? resource : &memory::default_resource()),
        capacity_(capacity), queues_(typename queue_map::allocator_type{resource_}),
        queue_order_(typename queue_order::allocator_type{resource_}) {}

  dispatcher(const dispatcher&) = delete;
  dispatcher& operator=(const dispatcher&) = delete;
  dispatcher(dispatcher&&) = delete;
  dispatcher& operator=(dispatcher&&) = delete;

  /** @brief 由宿主在首次跨模块使用前创建或复用队列。公共 Event 须在各模块有相同定义和 ABI。 */
  template <typename Event> [[nodiscard]] shared_event<Event> declare_event() {
    return shared_event<Event>{*this, assure_queue<Event>()};
  }

  /** @brief 插件在首次使用 Event 前绑定宿主队列。重复绑定各自持有；已创建的不同队列保持原样。 */
  template <typename Event>
  [[nodiscard]] result<event_binding, event_bind_error> bind_event(shared_event<Event> shared) {
    if (shared.owner_ != this)
      return unexpected{event_bind_error::wrong_dispatcher};
    const auto key = detail::event_type_key_of<Event>();
    auto [it, inserted] = queues_.try_emplace(key, binding_entry{shared.queue_, 1});
    if (!inserted) {
      if (auto* binding = std::get_if<binding_entry>(&it->second)) {
        if (binding->queue != shared.queue_)
          return unexpected{event_bind_error::type_already_used};
        ++binding->references;
      } else {
        if (std::get<queue_ptr>(it->second).get() != shared.queue_)
          return unexpected{event_bind_error::type_already_used};
        // 链接器可能已合并同类型的模块符号。宿主键始终和队列一起存活。
        return event_binding{nullptr, key};
      }
    }
    return event_binding{this, key};
  }

  /** @brief 查询 dispatcher 内部容器和队列使用的内存资源。 */
  [[nodiscard]] caors::memory::memory_resource* resource() const noexcept { return resource_; }

  /** @brief 返回所有事件类型队列中的待派发事件总数。 */
  [[nodiscard]] std::size_t size() const noexcept { return pending_count_; }

  /** @brief 停止接纳新入队事件。可重复调用，宿主随后用 update 排空或用 clear 丢弃。 */
  void close() noexcept { closed_ = true; }

  /** @brief 是否已停止接纳新入队事件。 */
  [[nodiscard]] bool closed() const noexcept { return closed_; }

  /** @brief 返回指定事件类型队列中的待派发事件数量。 */
  template <typename Event> [[nodiscard]] std::size_t size() const noexcept {
    const event_queue<Event>* queue = find_queue<Event>();
    return queue != nullptr ? queue->size() : 0;
  }

  /** @brief 判断是否没有任何待派发事件。 */
  [[nodiscard]] bool empty() const noexcept { return size() == 0; }

  /** @brief 判断指定事件类型队列是否没有待派发事件。 */
  template <typename Event> [[nodiscard]] bool empty() const noexcept { return size<Event>() == 0; }

  /** @brief 获取指定事件类型的订阅入口。 */
  template <typename Event> [[nodiscard]] core::sink<void(const Event&)> sink() {
    return assure_queue<Event>().sink();
  }

  /** @brief 尝试原地构造。满载或关闭时不构造，成功指针的借用期与 emplace 相同。 */
  template <typename Event, typename... Args>
  [[nodiscard]] result<Event*, enqueue_error> try_emplace(Args&&... args) {
    if (closed_)
      return unexpected{enqueue_error::closed};
    if (pending_count_ >= capacity_)
      return unexpected{enqueue_error::full};
    auto& event = assure_queue<Event>().emplace(std::forward<Args>(args)...);
    ++pending_count_;
    return std::addressof(event);
  }

  /** @brief 尝试复制或移动入队。满载或关闭时保留载荷，构造或分配异常原样传播。 */
  template <typename Event>
  [[nodiscard]] result<void, enqueue_error> try_enqueue(const Event& event) {
    auto accepted = try_emplace<Event>(event);
    if (!accepted)
      return unexpected{accepted.error()};
    return {};
  }

  /** @overload */
  template <typename Event>
    requires(!std::is_lvalue_reference_v<Event>)
  [[nodiscard]] result<void, enqueue_error> try_enqueue(Event&& event) {
    auto accepted = try_emplace<std::remove_cv_t<Event>>(std::forward<Event>(event));
    if (!accepted)
      return unexpected{accepted.error()};
    return {};
  }

  /** @brief 复制入队，要求队列开放且有余量。可预期的拒绝用 try_enqueue 处理。 */
  template <typename Event> void enqueue(const Event& event) { try_enqueue(event).value(); }

  /** @brief 移动入队，接纳条件同复制入口。 */
  template <typename Event>
    requires(!std::is_lvalue_reference_v<Event>)
  void enqueue(Event&& event) {
    try_enqueue(std::forward<Event>(event)).value();
  }

  /** @brief 原地构造，要求队列开放且有余量。返回的引用可能因后续入队、派发或清空失效。 */
  template <typename Event, typename... Args> Event& emplace(Args&&... args) {
    return *try_emplace<Event>(std::forward<Args>(args)...).value();
  }

  /** @brief 立即同步触发一个事件，不经过队列。 */
  template <typename Event> void trigger(const Event& event) {
    assure_queue<Event>().trigger(event);
  }

  /** @brief 派发指定事件类型当前已经入队的事件。派发期间新增事件会留到下一次 update。 */
  template <typename Event> void update() {
    if (queue_base* queue = find_queue<Event>())
      dispatch_batch({&queue, 1});
  }

  /** @brief 在第一个回调前固定所有类型的批次，再按类型首次使用顺序派发。 */
  void update() { dispatch_batch(queue_order_); }

  /** @brief 丢弃指定事件类型的待派发事件，不触发监听者。 */
  template <typename Event> void clear() noexcept {
    event_queue<Event>* queue = find_queue<Event>();
    if (queue != nullptr) {
      pending_count_ -= queue->clear();
    }
  }

  /** @brief 丢弃全部待派发事件，不触发监听者。 */
  void clear() noexcept {
    for (auto* queue : queue_order_) {
      pending_count_ -= queue->clear();
    }
  }

private:
  class queue_base {
  public:
    virtual ~queue_base() = default;
    virtual bool freeze() = 0;
    virtual void dispatch(std::size_t& pending_count) = 0;
    virtual void finish() noexcept = 0;
    virtual std::size_t clear() noexcept = 0;
    [[nodiscard]] virtual std::size_t size() const noexcept = 0;
  };

  void dispatch_batch(std::span<queue_base* const> queues) {
    if (!pending_count_)
      return;
    // 回调可以创建新类型或再次 update，因此先保存独立的队列指针和各自的批次。
    using batch_queues = containers::small_vector<queue_base*, 8>;
    batch_queues frozen{memory::allocator<queue_base*>{resource_}};
    frozen.reserve(queues.size());
    struct batch_scope {
      batch_queues& queues;
      ~batch_scope() {
        for (auto* queue : queues)
          queue->finish();
      }
    } scope{frozen};
    for (auto* queue : queues) {
      if (queue->freeze())
        frozen.push_back(queue);
    }
    for (auto* queue : frozen)
      queue->dispatch(pending_count_);
  }

  template <typename Event> class typed_event_queue final : public queue_base {
    struct chunk {
      explicit chunk(caors::memory::memory_resource* resource)
          : events(memory::allocator<Event>{resource}) {}
      containers::deque<Event> events;
      std::size_t next = 0;
    };
    using chunks = containers::list<chunk>;

  public:
    explicit typed_event_queue(caors::memory::memory_resource* resource)
        : pending_(memory::allocator<chunk>{resource}),
          active_(memory::allocator<chunks>{resource}), listeners_(resource) {}

    [[nodiscard]] core::sink<void(const Event&)> sink() noexcept {
      return core::sink<void(const Event&)>{listeners_};
    }

    template <typename... Args> Event& emplace(Args&&... args) {
      if (pending_.empty())
        pending_.emplace_back(pending_.get_allocator().resource());
      auto& event = pending_.back().events.emplace_back(std::forward<Args>(args)...);
      ++count_;
      return event;
    }

    void trigger(const Event& event) { listeners_.emit(event); }

    bool freeze() override {
      if (pending_.empty())
        return false;
      auto& batch = active_.emplace_back();
      batch.splice(batch.end(), pending_);
      return true;
    }

    void dispatch(std::size_t& pending_count) override {
      auto& batch = active_.back();
      for (auto& block : batch) {
        while (block.next < block.events.size()) {
          --count_;
          --pending_count;
          listeners_.emit(block.events[block.next++]);
        }
      }
    }

    void finish() noexcept override {
      auto& batch = active_.back();
      // 保留失败事件之后的原批次，再处理回调中新入队的事件。拼接不移动载荷或分配内存。
      batch.remove_if([](const chunk& block) { return block.next == block.events.size(); });
      // 回调失败时只可能首块已交付一部分，及时释放已消费载荷。
      if (!batch.empty()) {
        auto& first = batch.front();
        while (first.next != 0) {
          --first.next;
          first.events.pop_front();
        }
      }
      pending_.splice(pending_.begin(), batch);
      active_.pop_back();
    }

    std::size_t clear() noexcept override {
      pending_.clear();
      // 在途引用须活到回调返回，标记尚未派发的事件，由对应批次清理。
      for (auto& batch : active_)
        for (auto& block : batch)
          block.next = block.events.size();
      return std::exchange(count_, 0);
    }
    [[nodiscard]] std::size_t size() const noexcept override { return count_; }

  private:
    chunks pending_;
    containers::list<chunks> active_;
    core::signal<void(const Event&)> listeners_;
    std::size_t count_ = 0;
  };

  struct queue_deleter {
    struct lifetime_ops {
      using destroy_fn = void (*)(caors::memory::memory_resource* resource,
                                  queue_base* queue) noexcept;

      destroy_fn destroy = nullptr;

      [[nodiscard]] constexpr bool valid() const noexcept { return destroy != nullptr; }
    };

    void operator()(queue_base* queue) const noexcept {
      if (queue != nullptr && ops.valid()) {
        ops.destroy(resource, queue);
      }
    }

    caors::memory::memory_resource* resource = nullptr;
    lifetime_ops ops{};
  };

  using queue_ptr = std::unique_ptr<queue_base, queue_deleter>;
  using queue_order = containers::vector<queue_base*>;

  struct binding_entry {
    queue_base* queue;
    std::size_t references;
  };
  using queue_map =
      containers::unordered_map<detail::event_key, std::variant<queue_ptr, binding_entry>>;

  void release_binding(detail::event_key key) noexcept {
    auto it = queues_.find(key);
    if (--std::get<binding_entry>(it->second).references == 0)
      queues_.erase(it);
  }

  template <typename Event>
  [[nodiscard]] static queue_ptr make_queue_ptr(caors::memory::memory_resource* resource) {
    auto* queue = make<event_queue<Event>>(resource, resource);
    return queue_ptr{queue,
                     queue_deleter{resource, queue_deleter::lifetime_ops{&destroy_queue<Event>}}};
  }

  template <typename Event>
  static void destroy_queue(caors::memory::memory_resource* resource, queue_base* queue) noexcept {
    destroy(static_cast<event_queue<Event>*>(queue), resource);
  }

  template <typename Event> [[nodiscard]] event_queue<Event>* find_queue() noexcept {
    return const_cast<event_queue<Event>*>(std::as_const(*this).find_queue<Event>());
  }

  template <typename Event> [[nodiscard]] const event_queue<Event>* find_queue() const noexcept {
    const auto it = queues_.find(detail::event_type_key_of<Event>());
    if (it == queues_.end())
      return nullptr;
    const auto* owned = std::get_if<queue_ptr>(&it->second);
    return static_cast<const event_queue<Event>*>(
        owned ? owned->get() : std::get<binding_entry>(it->second).queue);
  }

  template <typename Event> [[nodiscard]] event_queue<Event>& assure_queue() {
    if (auto* existing = find_queue<Event>())
      return *existing;

    queue_ptr queue = make_queue_ptr<Event>(resource_);
    auto* raw = static_cast<event_queue<Event>*>(queue.get());
    queue_order_.push_back(raw);
    struct rollback_order {
      queue_order& order;
      bool committed = false;
      ~rollback_order() {
        if (!committed)
          order.pop_back();
      }
    } rollback{queue_order_};
    queues_.emplace(detail::event_type_key_of<Event>(), std::move(queue));
    rollback.committed = true;
    return *raw;
  }

  caors::memory::memory_resource* resource_ = nullptr;
  std::size_t capacity_;
  std::size_t pending_count_ = 0;
  bool closed_ = false;
  queue_map queues_;
  queue_order queue_order_;
};

} // namespace caors::events
